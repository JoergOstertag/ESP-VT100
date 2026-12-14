// Aeltere Terminal-Emulationen auf dem Bildspeicher von vt::Terminal, in
// historischer Reihenfolge. Jede hat einen kleinen eigenen Parser; die
// Bildoperationen (Zeichen setzen, rollen, loeschen) sind dieselben wie
// beim VT100. Arduino-frei, getestet in test/host/vt100_test.cpp.
//
// Quellen der Sequenzen: DEC VT52 DECscope User's Manual (EK-VT5X-OP),
// die terminfo-Eintraege "dumb", "vt52", "adm3a" und "h1500" (ncurses
// terminfo.src) sowie die Belegung der Hazeltine-1500-Cursoradresse.
#include "vt100.h"

namespace vt {

const EmulationInfo EMULATIONEN[(int)Emulation::ANZAHL] = {
    {"tty", "Glass-TTY (Fernschreiber-Verhalten)", 1963, "dumb"},
    {"vt52", "DEC VT52", 1975, "vt52"},
    {"adm3a", "Lear Siegler ADM-3A", 1976, "adm3a"},
    {"hz1500", "Hazeltine 1500", 1977, "h1500"},
    {"vt100", "DEC VT100 (ANSI, xterm-Farben)", 1978, "vt100 / xterm"},
};

bool emulationAusName(const char *name, Emulation &e) {
  for (int i = 0; i < (int)Emulation::ANZAHL; ++i) {
    const char *a = name, *b = EMULATIONEN[i].name;
    // Vergleich ohne Gross/klein, ohne <strings.h> (Arduino-frei)
    while (*a && *b && ((*a | 0x20) == (*b | 0x20))) ++a, ++b;
    if (*a == 0 && *b == 0) {
      e = (Emulation)i;
      return true;
    }
  }
  return false;
}

bool cursorSequenz(Emulation e, int z, int s, char *buf, size_t n) {
  if (n < 12) return false;
  switch (e) {
    case Emulation::VT52:  // ESC Y Zeile+32 Spalte+32
    case Emulation::ADM3A: // ESC = Zeile+32 Spalte+32
      buf[0] = 0x1B;
      buf[1] = e == Emulation::VT52 ? 'Y' : '=';
      buf[2] = (char)(z + 0x20);
      buf[3] = (char)(s + 0x20);
      buf[4] = 0;
      return true;
    case Emulation::HZ1500: {  // ~ DC1 Spalte Zeile; Werte < 32 um 96 versetzt
      auto wert = [](int v) { return (char)(v < 32 ? v + 0x60 : v); };
      buf[0] = '~';
      buf[1] = 0x11;
      buf[2] = wert(s);
      buf[3] = wert(z);
      buf[4] = 0;
      return true;
    }
    case Emulation::VT100: {
      // ohne snprintf, damit die Bibliothek nichts weiter braucht
      int i = 0;
      buf[i++] = 0x1B;
      buf[i++] = '[';
      const int teile[2] = {z + 1, s + 1};
      for (int k = 0; k < 2; ++k) {
        const int v = teile[k];
        if (v >= 10) buf[i++] = (char)('0' + v / 10);
        buf[i++] = (char)('0' + v % 10);
        buf[i++] = k == 0 ? ';' : 'H';
      }
      buf[i] = 0;
      return true;
    }
    default:
      return false;
  }
}

const char *loeschSequenz(Emulation e) {
  switch (e) {
    case Emulation::VT52:
      return "\x1bH\x1bJ";
    case Emulation::ADM3A:
      return "\x1a";
    case Emulation::HZ1500:
      return "~\x1c";
    case Emulation::VT100:
      return "\x1b[H\x1b[2J";
    default:
      return nullptr;
  }
}

namespace {

// VT52-Grafikzeichensatz (ESC F), Zeichen 0x5F..0x7E -> CP437. Laut
// VT52-Handbuch: a = Vollblock, b..e = Brueche 1/ 3/ 5/ 7/, f Grad,
// g plus/minus, h Pfeil rechts, i Auslassung, j geteilt, k Pfeil unten,
// l..s waagerechte Striche in Rasterzeile 0..7, t..} tiefgestellte 0..9,
// ~ Absatzzeichen. Was CP437 nicht hat, wird angenaehert.
const uint8_t VT52_GRAFIK[32] = {
    ' ',  ' ',  0xDB, '1',  '3',  '5',  '7',  0xF8,  // _ ` a b c d e f
    0xF1, 0x1A, 0xFA, 0xF6, 0x19, 0xDF, 0xDF, 0xDF,  // g h i j k l m n
    0xC4, 0xC4, 0xDC, 0xDC, '_',  '0',  '1',  '2',   // o p q r s t u v
    '3',  '4',  '5',  '6',  '7',  '8',  '9',  0x14,  // w x y z { | } ~
};

// Steuerzeichen, die VT52, ADM-3A und Hazeltine wie ein Fernschreiber
// auswerten; VT, FF, SO, SI usw. haben dort keine Wirkung.
inline bool fsSteuer(uint8_t b) { return b == 0x07 || b == 0x08 || b == 0x09 || b == 0x0A || b == 0x0D; }

// Hazeltine: Adressbyte -> 0-basierte Position. Werte 0..31 duerfen auch
// um 96 versetzt (0x60..0x7F) kommen, damit keine Steuerzeichen im Strom
// stehen; ein gesetztes Bit 7 (Paritaet) wird ignoriert.
inline int hzAdresse(uint8_t b) {
  int v = b & 0x7F;
  return v >= 0x60 ? v - 0x60 : v;
}

}  // namespace

// ------------------------------------------------------------ gemeinsam

void Terminal::feedEinfach(uint8_t b) {
  if (vt52_modus_) {
    feedVt52(b);
    return;
  }
  switch (emu_) {
    case Emulation::TTY:
      feedTty(b);
      break;
    case Emulation::VT52:
      feedVt52(b);
      break;
    case Emulation::ADM3A:
      feedAdm3a(b);
      break;
    case Emulation::HZ1500:
      feedHz1500(b);
      break;
    default:
      break;
  }
}

// Nicht unterstuetzte Sequenz zaehlen und druckbar merken, z.B. "ESC x"
// oder "~ ^S" (Steuerzeichen als ^X).
void Terminal::einfachUnbekannt(const char *praefix, uint8_t b) {
  stat_.unbekannt++;
  char *d = stat_.letzte_unbekannt;
  // Platz fuer ' ', bis zu 2 Zeichen und die 0 am Ende freihalten
  const int max = (int)sizeof(stat_.letzte_unbekannt) - 4;
  int n = 0;
  while (*praefix && n < max) d[n++] = *praefix++;
  d[n++] = ' ';
  if (b < 0x20) {
    d[n++] = '^';
    d[n++] = (char)(b + 0x40);
  } else {
    d[n++] = (b < 0x7F) ? (char)b : '?';
  }
  d[n] = 0;
}

void Terminal::cursorRechts() {
  if (cs_ < spalten_ - 1) cs_++;
  wrapnext_ = false;
}

void Terminal::cursorLinks() {
  if (cs_ > 0) cs_--;
  wrapnext_ = false;
}

void Terminal::bildLoeschenHome() {
  loeschenZeilen(0, zeilen_);
  cz_ = cs_ = 0;
  wrapnext_ = false;
}

// ------------------------------------------------- Glass-TTY (ab 1963)
//
// Verhalten eines Fernschreibers auf dem Bildschirm (terminfo "dumb"):
// druckbare Zeichen, CR, LF (rollt in der letzten Zeile), BS, HT, BEL.
// Alles andere -- auch ESC -- wird ignoriert, nicht angezeigt.
void Terminal::feedTty(uint8_t b) {
  if (b >= 0x20 && b != 0x7F) {
    textByte(b);
    return;
  }
  switch (b) {
    case 0x07:
    case 0x08:
    case 0x09:
    case 0x0A:
    case 0x0D:
      steuerzeichen(b);
      break;
    default:
      break;
  }
}

// ----------------------------------------------------- DEC VT52 (1975)
//
// Sequenzen: ESC A/B/C/D Cursor hoch/runter/rechts/links (ohne Rollen),
// ESC H Home, ESC I Zeile hoch mit Rollen, ESC J/K loeschen bis Bild-/
// Zeilenende, ESC Y z s Cursoradresse (+32), ESC F/G Grafik an/aus,
// ESC Z Kennung. Kein automatischer Zeilenumbruch.
// Auch fuer den VT52-Modus des VT100 (DECANM): dort ESC < zurueck nach
// ANSI und die Kennung "ESC / Z" statt "ESC / K".
void Terminal::feedVt52(uint8_t b) {
  switch (ez_) {
    case EZ::ADR_ERST:  // ESC Y <Zeile>
    case EZ::ADR_ZWEIT: // ESC Y z <Spalte>
      if (b == 0x1B) {  // neue Sequenz bricht die Adresse ab
        ez_ = EZ::ESC;
        return;
      }
      if (b < 0x20) {  // Steuerzeichen wirken auch hier
        if (fsSteuer(b)) steuerzeichen(b);
        return;
      }
      if (ez_ == EZ::ADR_ERST) {
        adr_erst_ = b - 0x20;
        ez_ = EZ::ADR_ZWEIT;
        return;
      }
      // Laut Handbuch: Zeile ausserhalb -> Zeile bleibt; Spalte
      // ausserhalb -> rechter Rand.
      if (adr_erst_ < zeilen_) cz_ = adr_erst_;
      cs_ = (b - 0x20) < spalten_ ? (b - 0x20) : spalten_ - 1;
      wrapnext_ = false;
      ez_ = EZ::GRUND;
      return;

    case EZ::ESC:
      ez_ = EZ::GRUND;
      if (b < 0x20 && b != 0x1B) {
        if (fsSteuer(b)) steuerzeichen(b);
        ez_ = EZ::ESC;
        return;
      }
      stat_.sequenzen++;
      switch (b) {
        case 'A':
          cursorHoch(1);
          break;
        case 'B':
          cursorRunter(1);
          break;
        case 'C':
          cursorRechts();
          break;
        case 'D':
          cursorLinks();
          break;
        case 'F':
          vt52_grafik_ = true;
          break;
        case 'G':
          vt52_grafik_ = false;
          break;
        case 'H':
          cz_ = cs_ = 0;
          wrapnext_ = false;
          break;
        case 'I':
          rueckwaerts();
          wrapnext_ = false;
          break;
        case 'J':
          loeschen(cz_, cs_, spalten_);
          loeschenZeilen(cz_ + 1, zeilen_);
          break;
        case 'K':
          loeschen(cz_, cs_, spalten_);
          break;
        case 'Y':
          ez_ = EZ::ADR_ERST;
          break;
        case 'Z':
          antworte(vt52_modus_ ? "\x1b/Z" : "\x1b/K");
          break;
        case '<':
          if (vt52_modus_) {
            vt52_modus_ = false;  // zurueck in den ANSI-Modus des VT100
            vt52_grafik_ = false;
            zustand_ = Zustand::GRUND;
          } else {
            einfachUnbekannt("ESC", b);
          }
          break;
        case 0x1B:
          ez_ = EZ::ESC;  // ESC ESC: das zweite beginnt neu
          break;
        // Tastenfeld, Bildhalten und Drucker: nichts darzustellen
        case '=':
        case '>':
        case '[':
        case '\\':
        case ']':
        case 'V':
        case 'W':
        case 'X':
        case '^':
        case '_':
          break;
        default:
          einfachUnbekannt("ESC", b);
          break;
      }
      return;

    case EZ::GRUND:
      if (b == 0x1B) {
        ez_ = EZ::ESC;
        return;
      }
      if (b < 0x20) {
        if (fsSteuer(b)) steuerzeichen(b);
        return;
      }
      if (b == 0x7F) return;
      if (vt52_grafik_ && b >= 0x5F && b <= 0x7E) {
        zeichen(VT52_GRAFIK[b - 0x5F]);
        return;
      }
      textByte(b);
      return;
  }
}

// ------------------------------------------ Lear Siegler ADM-3A (1976)
//
// Nur Steuerzeichen und eine einzige ESC-Sequenz (terminfo "adm3a"):
// ^H links, ^L rechts, ^K hoch, ^J runter (rollt unten), ^M Zeilenanfang,
// ^^ Home, ^Z Bild loeschen, ^G Klingel, ESC = z s Cursoradresse (+32).
// Mit automatischem Zeilenumbruch.
void Terminal::feedAdm3a(uint8_t b) {
  switch (ez_) {
    case EZ::ADR_ERST:
    case EZ::ADR_ZWEIT:
      if (b == 0x1B) {
        ez_ = EZ::ESC;
        return;
      }
      if (b < 0x20) return;  // Adressbytes sind immer >= 0x20
      if (ez_ == EZ::ADR_ERST) {
        adr_erst_ = b - 0x20;
        ez_ = EZ::ADR_ZWEIT;
        return;
      }
      cursorAuf(adr_erst_, b - 0x20);  // klemmt auf den Bildschirm
      ez_ = EZ::GRUND;
      return;

    case EZ::ESC:
      ez_ = EZ::GRUND;
      stat_.sequenzen++;
      if (b == '=')
        ez_ = EZ::ADR_ERST;
      else if (b == 0x1B)
        ez_ = EZ::ESC;
      else
        einfachUnbekannt("ESC", b);
      return;

    case EZ::GRUND:
      break;
  }
  if (b >= 0x20) {
    if (b != 0x7F) textByte(b);
    return;
  }
  switch (b) {
    case 0x1B:
      ez_ = EZ::ESC;
      break;
    case 0x07:
    case 0x08:
    case 0x0A:
    case 0x0D:
      steuerzeichen(b);
      break;
    case 0x0B:  // ^K hoch, ohne Rollen
      cursorHoch(1);
      break;
    case 0x0C:  // ^L rechts
      cursorRechts();
      break;
    case 0x1A:  // ^Z Bild loeschen
      bildLoeschenHome();
      break;
    case 0x1E:  // ^^ Home
      cz_ = cs_ = 0;
      wrapnext_ = false;
      break;
    default:
      break;
  }
}

// ---------------------------------------- Hazeltine 1500 (ca. 1977)
//
// Einleitungszeichen ist die Tilde '~' (ein Schalter am Geraet erlaubt
// auch ESC; beides wird angenommen) -- eine Tilde ist deshalb nicht
// darstellbar. Nach terminfo "h1500":
//   ~ ^Q s z  Cursoradresse (erst Spalte, dann Zeile)
//   ~ ^R Home, ~ ^L hoch, ~ ^K runter, ^P rechts, ^H links
//   ~ ^\ Bild loeschen, ~ ^O bis Zeilenende, ~ ^X bis Bildende
//   ~ ^Z Zeile einfuegen, ~ ^S Zeile loeschen
//   ~ ^Y Hintergrund (halbhell), ~ ^_ Vordergrund (normal)
// Mit automatischem Zeilenumbruch.
void Terminal::feedHz1500(uint8_t b) {
  switch (ez_) {
    case EZ::ADR_ERST:  // Spalte
      adr_erst_ = hzAdresse(b);
      ez_ = EZ::ADR_ZWEIT;
      return;
    case EZ::ADR_ZWEIT:  // Zeile
      cursorAuf(hzAdresse(b), adr_erst_);
      ez_ = EZ::GRUND;
      return;

    case EZ::ESC: {
      ez_ = EZ::GRUND;
      stat_.sequenzen++;
      const char praefix[2] = {(char)ez_lead_, 0};
      switch (b) {
        case 0x11:
          ez_ = EZ::ADR_ERST;
          break;
        case 0x12:
          cz_ = cs_ = 0;
          wrapnext_ = false;
          break;
        case 0x0C:
          cursorHoch(1);
          break;
        case 0x0B:
          cursorRunter(1);
          break;
        case 0x1C:
          bildLoeschenHome();
          break;
        case 0x1D:  // Vordergrund loeschen: ohne Felder = alles loeschen
          loeschenZeilen(0, zeilen_);
          break;
        case 0x0F:
          loeschen(cz_, cs_, spalten_);
          break;
        case 0x18:
        case 0x17:  // Vordergrund bis Bildende: ohne Felder = alles
          loeschen(cz_, cs_, spalten_);
          loeschenZeilen(cz_ + 1, zeilen_);
          break;
        case 0x1A:
          runterRollen(cz_, unten_, 1);
          cs_ = 0;
          wrapnext_ = false;
          break;
        case 0x13:
          hochRollen(cz_, unten_, 1);
          cs_ = 0;
          wrapnext_ = false;
          break;
        case 0x19:
          attr_ |= A_HALB;
          break;
        case 0x1F:
          attr_ &= (uint8_t)~A_HALB;
          break;
        case 0x05:  // Cursorposition lesen: Antwortformat unbelegt
        default:
          einfachUnbekannt(ez_lead_ == 0x1B ? "ESC" : praefix, b);
          break;
      }
      return;
    }

    case EZ::GRUND:
      break;
  }
  if (b == '~' || b == 0x1B) {
    ez_lead_ = b;
    ez_ = EZ::ESC;
    return;
  }
  if (b >= 0x20) {
    if (b != 0x7F) textByte(b);
    return;
  }
  switch (b) {
    case 0x07:
    case 0x08:
    case 0x09:
    case 0x0A:
    case 0x0D:
      steuerzeichen(b);
      break;
    case 0x10:  // DLE: rechts
      cursorRechts();
      break;
    default:
      break;
  }
}

}  // namespace vt

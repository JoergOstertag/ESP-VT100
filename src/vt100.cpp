// VT100/ANSI-Terminalmodell -- siehe vt100.h. Arduino-frei.
#include "vt100.h"

#include <stdio.h>
#include <string.h>

namespace vt {

namespace {

// Unicode-Codepunkte der CP437-Zeichen 0x80..0xFF (Standardbelegung).
const uint16_t CP437_HOCH[128] = {
    0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7,  // 80
    0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5,  // 88
    0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9,  // 90
    0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x20A7, 0x0192,  // 98
    0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA,  // A0
    0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB,  // A8
    0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556,  // B0
    0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,  // B8
    0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F,  // C0
    0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,  // C8
    0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B,  // D0
    0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,  // D8
    0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4,  // E0
    0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6, 0x03B5, 0x2229,  // E8
    0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248,  // F0
    0x00B0, 0x2219, 0x00B7, 0x221A, 0x207F, 0x00B2, 0x25A0, 0x00A0,  // F8
};

// Haeufige Zeichen ausserhalb von CP437 -> naechstliegendes Glyph.
struct Ersatz {
  uint16_t cp;
  uint8_t glyph;
};
const Ersatz ERSATZ[] = {
    {0x2022, 0x07}, {0x25CF, 0x07}, {0x2190, 0x1B}, {0x2191, 0x18}, {0x2192, 0x1A},
    {0x2193, 0x19}, {0x00A7, 0x15}, {0x00B6, 0x14}, {0x2018, '\''}, {0x2019, '\''},
    {0x201C, '"'},  {0x201D, '"'},  {0x2013, '-'},  {0x2014, '-'},  {0x2026, 0xFA},
    {0x256D, 0xDA}, {0x256E, 0xBF}, {0x256F, 0xD9}, {0x2570, 0xC0}, {0x2501, 0xC4},
    {0x2503, 0xB3}, {0x250F, 0xDA}, {0x2513, 0xBF}, {0x2517, 0xC0}, {0x251B, 0xD9},
    {0x2523, 0xC3}, {0x252B, 0xB4}, {0x2533, 0xC2}, {0x253B, 0xC1}, {0x254B, 0xC5},
    {0x25B2, 0x1E}, {0x25BC, 0x1F}, {0x25BA, 0x10}, {0x25C4, 0x11}, {0x2713, 0xFB},
    {0x00D7, 'x'},  {0x20AC, 'E'},  {0x00AD, '-'},
};

// DEC Special Graphics (ESC ( 0), Zeichen 0x5F..0x7E -> CP437
const uint8_t DEC_GRAFIK[32] = {
    ' ',  0x04, 0xB1, 0xFE, 0xFE, 0xFE, 0xFE, 0xF8,  // _ ` a b c d e f
    0xF1, 0xFE, 0xFE, 0xD9, 0xBF, 0xDA, 0xC0, 0xC5,  // g h i j k l m n
    0xC4, 0xC4, 0xC4, 0xC4, '_',  0xC3, 0xB4, 0xC1,  // o p q r s t u v
    0xC2, 0xB3, 0xF3, 0xF2, 0xE3, '#',  0x9C, 0xFA,  // w x y z { | } ~
};

inline int klemm(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// 256-Farben/RGB auf die 16 ANSI-Farben abbilden (grob, aber lesbar).
uint8_t rgbAuf16(int r, int g, int b) {
  const int hell = (r > 191 || g > 191 || b > 191) ? 8 : 0;
  const int schwelle = 64;
  int idx = (r > schwelle ? 1 : 0) | (g > schwelle ? 2 : 0) | (b > schwelle ? 4 : 0);
  if (idx == 0 && (r + g + b) > 120) idx = 7;  // dunkles Grau
  if (idx == 7 && !hell && (r + g + b) < 400) return 8;  // grau
  return (uint8_t)(idx | hell);
}

uint8_t farbe256(int n) {
  if (n < 0) return FARBE_STD;
  if (n < 16) return (uint8_t)n;
  if (n < 232) {
    n -= 16;
    const int stufen[6] = {0, 95, 135, 175, 215, 255};
    return rgbAuf16(stufen[(n / 36) % 6], stufen[(n / 6) % 6], stufen[n % 6]);
  }
  if (n < 256) {
    const int g = 8 + (n - 232) * 10;
    return g < 60 ? 0 : (g < 140 ? 8 : (g < 220 ? 7 : 15));
  }
  return FARBE_STD;
}

}  // namespace

Terminal::Terminal() {
  groesse(80, 24);
}

void Terminal::groesse(int spalten, int zeilen) {
  spalten_ = klemm(spalten, 20, MAX_SPALTEN);
  zeilen_ = klemm(zeilen, MIN_ZEILEN, MAX_ZEILEN);
  reset();
}

Zelle Terminal::leer() const {
  // "Background color erase" wie xterm: geloeschte Zellen bekommen den
  // aktuellen Hintergrund, aber keine anderen Attribute.
  Zelle z;
  z.glyph = ' ';
  z.vg = FARBE_STD;
  z.hg = (attr_ & A_INVERS) ? FARBE_STD : hg_;
  z.attr = 0;
  return z;
}

void Terminal::reset() {
  // Der Verlauf bleibt (ESC c, Groessenwechsel), die Ansicht springt ans Ende.
  versatz_ = 0;
  vg_ = hg_ = FARBE_STD;
  attr_ = 0;
  alt_aktiv_ = false;
  const Zelle l = leer();
  for (int i = 0; i < MAX_ZEILEN * MAX_SPALTEN; ++i) haupt_[i] = alt_[i] = l;
  cz_ = cs_ = 0;
  wrapnext_ = false;
  oben_ = 0;
  unten_ = zeilen_ - 1;
  origin_ = false;
  autowrap_ = true;
  cursor_an_ = true;
  einfuegen_ = false;
  lnm_ = false;
  cursor_anw_ = false;
  block_anw_ = false;
  scr_invers_ = false;
  g0_ = g1_ = 'B';
  gl_g1_ = false;
  letztes_glyph_ = ' ';
  zustand_ = Zustand::GRUND;
  utf8_rest_ = 0;
  // Einfache Emulationen: Parser auf Anfang. Der VT52 bricht am rechten
  // Rand nicht um (Zeichen ueberschreiben die letzte Spalte).
  ez_ = EZ::GRUND;
  vt52_modus_ = false;
  vt52_grafik_ = false;
  if (emu_ == Emulation::VT52) autowrap_ = false;
  tabsVorgabe();
  speichern();
  gesp_haupt_ = gesp_;
  allesGeaendert();
}

void Terminal::emulation(Emulation e) {
  if ((int)e >= (int)Emulation::ANZAHL) e = Emulation::VT100;
  emu_ = e;
  reset();
}

void Terminal::tabsVorgabe() {
  for (int i = 0; i < MAX_SPALTEN; ++i) tabs_[i] = (i % 8 == 0) && i > 0;
}

void Terminal::geaendertLoeschen() { memset(dirty_, 0, sizeof(dirty_)); }
void Terminal::allesGeaendert() { memset(dirty_, 1, sizeof(dirty_)); }

int Terminal::zeileText(int z, char *buf, int max) const {
  int n = 0;
  for (int s = 0; s < spalten_ && n < max - 1; ++s) buf[n++] = (char)zelle(z, s).glyph;
  while (n > 0 && buf[n - 1] == ' ') --n;
  buf[n] = 0;
  return n;
}

int Terminal::ansichtText(int z, char *buf, int max) const {
  int n = 0;
  for (int s = 0; s < spalten_ && n < max - 1; ++s) buf[n++] = (char)ansichtZelle(z, s).glyph;
  while (n > 0 && buf[n - 1] == ' ') --n;
  buf[n] = 0;
  return n;
}

void Terminal::verlaufPuffer(Zelle *puf, int zeilen) {
  verlauf_ = zeilen > 0 ? puf : nullptr;
  verlauf_max_ = verlauf_ ? zeilen : 0;
  verlaufLoeschen();
}

void Terminal::verlaufLoeschen() {
  verlauf_start_ = verlauf_anzahl_ = 0;
  ansichtEnde();
}

void Terminal::verlaufAblegen(int zeile) {
  if (!verlauf_) return;
  int ziel;
  if (verlauf_anzahl_ < verlauf_max_) {
    ziel = (verlauf_start_ + verlauf_anzahl_++) % verlauf_max_;
  } else {  // voll: die aelteste Zeile ueberschreiben
    ziel = verlauf_start_;
    verlauf_start_ = (verlauf_start_ + 1) % verlauf_max_;
  }
  memcpy(&verlauf_[ziel * MAX_SPALTEN], &haupt_[zeile * MAX_SPALTEN], sizeof(Zelle) * MAX_SPALTEN);
}

void Terminal::blaettern(int n) {
  int v = versatz_ + n;
  if (v > verlauf_anzahl_) v = verlauf_anzahl_;
  if (v < 0) v = 0;
  if (v != versatz_) {
    versatz_ = v;
    allesGeaendert();
  }
}

const Zelle &Terminal::ansichtZelle(int z, int s) const {
  if (z >= versatz_) return zelle(z - versatz_, s);
  // z < versatz_: Verlaufszeile, 1 = juengste
  const int alter = versatz_ - z;
  const int idx = (verlauf_start_ + verlauf_anzahl_ - alter) % verlauf_max_;
  return verlauf_[idx * MAX_SPALTEN + s];
}

void Terminal::antworte(const char *s) {
  if (antwort_) antwort_(s, strlen(s), antwort_ctx_);
}

int Terminal::param(int i, int vorgabe) const {
  if (i >= nparams_ || params_[i] <= 0) return vorgabe;
  return params_[i];
}

// ---------------------------------------------------------------- Eingabe

uint8_t Terminal::uebersetzen(uint32_t cp) const {
  if (cp < 0x80) {
    const uint8_t satz = gl_g1_ ? g1_ : g0_;
    if (satz == '0' && cp >= 0x5F && cp <= 0x7E) return DEC_GRAFIK[cp - 0x5F];
    if (satz == 'A' && cp == '#') return 0x9C;  // UK: Pfund
    return (uint8_t)cp;
  }
  for (int i = 0; i < 128; ++i)
    if (CP437_HOCH[i] == cp) return (uint8_t)(0x80 + i);
  for (const Ersatz &e : ERSATZ)
    if (e.cp == cp) return e.glyph;
  return '?';
}

void Terminal::feed(uint8_t b) {
  stat_.bytes++;
  ansichtEnde();
  // Aeltere Emulationen und der VT52-Modus des VT100 haben eigene Parser
  if (emu_ != Emulation::VT100 || vt52_modus_) {
    feedEinfach(b);
    return;
  }

  // CAN/SUB brechen jede Sequenz ab, ESC beginnt immer eine neue (ausser in
  // einem String, dort kann ESC \ das Ende sein).
  if (b == 0x18 || b == 0x1A) {
    zustand_ = Zustand::GRUND;
    utf8_rest_ = 0;
    if (b == 0x1A) zeichen('?');
    return;
  }
  if (b == 0x1B) {
    if (zustand_ == Zustand::STRING) {
      zustand_ = Zustand::STRING_ESC;
      return;
    }
    zustand_ = Zustand::ESC;
    zwischen_ = 0;
    utf8_rest_ = 0;
    seq_len_ = 0;
    return;
  }

  switch (zustand_) {
    case Zustand::STRING:
      if (b == 0x07) zustand_ = Zustand::GRUND;  // OSC endet auch mit BEL
      return;
    case Zustand::STRING_ESC:
      zustand_ = (b == '\\') ? Zustand::GRUND : Zustand::STRING;
      return;
    default:
      break;
  }

  // Steuerzeichen wirken auch mitten in ESC/CSI (wie beim echten VT100).
  if (b < 0x20) {
    steuerzeichen(b);
    return;
  }
  if (b == 0x7F) return;  // DEL wird ignoriert

  if (seq_len_ < sizeof(seq_) - 1 && zustand_ != Zustand::GRUND) seq_[seq_len_++] = (char)b;

  switch (zustand_) {
    case Zustand::GRUND:
      break;
    case Zustand::ESC:
      if (b == '[') {
        zustand_ = Zustand::CSI;
        nparams_ = 0;
        param_begonnen_ = false;
        naechster_dp_ = false;
        privat_ = 0;
        zwischen_ = 0;
        for (int i = 0; i < MAX_PARAM; ++i) {
          params_[i] = 0;
          doppelpunkt_[i] = false;
        }
      } else if (b == ']' || b == 'P' || b == 'X' || b == '^' || b == '_') {
        zustand_ = Zustand::STRING;  // OSC/DCS/SOS/PM/APC: Inhalt verwerfen
      } else if (b >= 0x20 && b <= 0x2F) {
        zwischen_ = b;
        zustand_ = Zustand::ESC_ZWISCHEN;
      } else {
        zustand_ = Zustand::GRUND;
        escEnde(b);
      }
      return;
    case Zustand::ESC_ZWISCHEN:
      if (b >= 0x20 && b <= 0x2F) return;
      zustand_ = Zustand::GRUND;
      escEnde(b);
      return;
    case Zustand::CSI:
      if (b >= '0' && b <= '9') {
        if (!param_begonnen_) {
          if (nparams_ < MAX_PARAM) {
            nparams_++;
            doppelpunkt_[nparams_ - 1] = naechster_dp_;
          }
          param_begonnen_ = true;
        }
        int &p = params_[nparams_ - 1];
        if (p < 100000) p = p * 10 + (b - '0');
      } else if (b == ';' || b == ':') {
        if (!param_begonnen_ && nparams_ < MAX_PARAM) {  // leerer Parameter
          nparams_++;
          doppelpunkt_[nparams_ - 1] = naechster_dp_;
        }
        param_begonnen_ = false;
        naechster_dp_ = (b == ':');
      } else if (b >= 0x3C && b <= 0x3F) {
        if (nparams_ == 0 && !param_begonnen_ && privat_ == 0)
          privat_ = b;
        else
          zustand_ = Zustand::CSI_IGNORE;
      } else if (b >= 0x20 && b <= 0x2F) {
        zwischen_ = b;
      } else if (b >= 0x40 && b <= 0x7E) {
        zustand_ = Zustand::GRUND;
        csiEnde(b);
      } else {
        zustand_ = Zustand::CSI_IGNORE;
      }
      return;
    case Zustand::CSI_IGNORE:
      if (b >= 0x40 && b <= 0x7E) {
        zustand_ = Zustand::GRUND;
        unbekannt(b);
      }
      return;
    default:
      return;
  }

  // GRUND: druckbares Zeichen
  textByte(b);
}

// Druckbares Byte (>= 0x20, nicht DEL) im Grundzustand eines Parsers:
// ASCII ueber den aktiven Zeichensatz, sonst UTF-8 oder Latin-1 nach CP437.
// Gemeinsam fuer VT100 und die einfachen Emulationen (emulationen.cpp).
void Terminal::textByte(uint8_t b) {
  if (b < 0x80) {
    utf8_rest_ = 0;
    zeichen(uebersetzen(b));
    return;
  }
  if (!utf8_) {
    if (b >= 0xA0) zeichen(uebersetzen(b));  // Latin-1; 0x80..0x9F (C1) ignorieren
    return;
  }
  if (utf8_rest_ > 0 && (b & 0xC0) == 0x80) {
    utf8_cp_ = (utf8_cp_ << 6) | (b & 0x3F);
    if (--utf8_rest_ == 0) {
      // Ueberlange 3-/4-Byte-Folgen (E0 80.., F0 80..) ergeben Codepunkte
      // < 0x800 bzw. < 0x10000, Surrogate sind in UTF-8 verboten: als '?'
      // zeigen, damit nie ein Steuerzeichen-Glyph (z.B. 0x00) entsteht.
      const bool ungueltig = utf8_cp_ < 0x80 || (utf8_cp_ >= 0xD800 && utf8_cp_ <= 0xDFFF) ||
                             utf8_cp_ > 0x10FFFF;
      zeichen(ungueltig ? '?' : uebersetzen(utf8_cp_));
    }
    return;
  }
  if (utf8_rest_ > 0) zeichen('?');  // abgebrochene Folge
  // Gueltige Startbytes nach RFC 3629: C2..DF (2 Byte), E0..EF (3),
  // F0..F4 (4). Alles andere -- verwaistes Folgebyte 80..BF, C0/C1
  // (nur fuer ueberlange Folgen), F5..FF (jenseits U+10FFFF) -- wird '?'.
  if (b >= 0xC2 && b <= 0xDF) {
    utf8_cp_ = b & 0x1F;
    utf8_rest_ = 1;
  } else if (b >= 0xE0 && b <= 0xEF) {
    utf8_cp_ = b & 0x0F;
    utf8_rest_ = 2;
  } else if (b >= 0xF0 && b <= 0xF4) {
    utf8_cp_ = b & 0x07;
    utf8_rest_ = 3;
  } else {
    utf8_rest_ = 0;
    zeichen('?');
  }
}

void Terminal::zeichen(uint8_t glyph) {
  if (wrapnext_ && autowrap_) {
    cs_ = 0;
    zeilenvorschub();
  }
  wrapnext_ = false;
  if (einfuegen_) {
    Zelle *z = &at(cz_, 0);
    memmove(&z[cs_ + 1], &z[cs_], sizeof(Zelle) * (spalten_ - cs_ - 1));
  }
  Zelle &c = at(cz_, cs_);
  c.glyph = glyph;
  c.vg = vg_;
  c.hg = hg_;
  c.attr = attr_;
  dirty_[cz_] = true;
  letztes_glyph_ = glyph;
  if (cs_ == spalten_ - 1)
    wrapnext_ = autowrap_;
  else
    cs_++;
}

void Terminal::steuerzeichen(uint8_t b) {
  switch (b) {
    case 0x05:  // ENQ: Antwortkennung -- keine
      break;
    case 0x07:
      if (klingel_) klingel_(klingel_ctx_);
      break;
    case 0x08:  // BS
      if (cs_ > 0) cs_--;
      wrapnext_ = false;
      break;
    case 0x09: {  // HT
      int s = cs_ + 1;
      while (s < spalten_ - 1 && !tabs_[s]) s++;
      cs_ = s < spalten_ ? s : spalten_ - 1;
      break;
    }
    case 0x0A:
    case 0x0B:
    case 0x0C:
      zeilenvorschub();
      if (lnm_ || lf_cr_) cs_ = 0;
      wrapnext_ = false;
      break;
    case 0x0D:
      cs_ = 0;
      wrapnext_ = false;
      break;
    case 0x0E:
      gl_g1_ = true;
      break;
    case 0x0F:
      gl_g1_ = false;
      break;
    default:
      break;
  }
}

// ------------------------------------------------------------- Bewegungen

void Terminal::zeilenvorschub() {
  if (cz_ == unten_)
    hochRollen(oben_, unten_, 1);
  else if (cz_ < zeilen_ - 1)
    cz_++;
}

void Terminal::rueckwaerts() {
  if (cz_ == oben_)
    runterRollen(oben_, unten_, 1);
  else if (cz_ > 0)
    cz_--;
}

void Terminal::hochRollen(int oben, int unten, int n) {
  if (n <= 0) return;
  const int hoehe = unten - oben + 1;
  if (n > hoehe) n = hoehe;
  // Was oben aus dem Hauptbild rollt, kommt in den Verlauf.
  if (oben == 0 && !alt_aktiv_)
    for (int i = 0; i < n; ++i) verlaufAblegen(i);
  Zelle *b = bild();
  memmove(&b[oben * MAX_SPALTEN], &b[(oben + n) * MAX_SPALTEN],
          sizeof(Zelle) * MAX_SPALTEN * (hoehe - n));
  loeschenZeilen(unten - n + 1, unten + 1);
  for (int z = oben; z <= unten; ++z) dirty_[z] = true;
}

void Terminal::runterRollen(int oben, int unten, int n) {
  if (n <= 0) return;
  const int hoehe = unten - oben + 1;
  if (n > hoehe) n = hoehe;
  Zelle *b = bild();
  memmove(&b[(oben + n) * MAX_SPALTEN], &b[oben * MAX_SPALTEN],
          sizeof(Zelle) * MAX_SPALTEN * (hoehe - n));
  loeschenZeilen(oben, oben + n);
  for (int z = oben; z <= unten; ++z) dirty_[z] = true;
}

void Terminal::loeschen(int z, int von, int bis) {
  von = klemm(von, 0, spalten_);
  bis = klemm(bis, 0, spalten_);
  const Zelle l = leer();
  for (int s = von; s < bis; ++s) at(z, s) = l;
  dirty_[z] = true;
}

void Terminal::loeschenZeilen(int von, int bis) {
  for (int z = von; z < bis; ++z) loeschen(z, 0, MAX_SPALTEN);
}

void Terminal::klemmen() {
  cs_ = klemm(cs_, 0, spalten_ - 1);
  if (origin_)
    cz_ = klemm(cz_, oben_, unten_);
  else
    cz_ = klemm(cz_, 0, zeilen_ - 1);
}

// CUU/CPL: n Zeilen hoch. Steht der Cursor im oder unter dem Rollbereich,
// haelt er an dessen Oberkante (VT100/xterm), sonst erst am Bildrand.
void Terminal::cursorHoch(int n) {
  const int alt = cz_;
  cz_ -= n;
  if (alt >= oben_ && cz_ < oben_) cz_ = oben_;
  wrapnext_ = false;
  klemmen();
}

// CUD/VPR/CNL: n Zeilen runter, haelt entsprechend an der Unterkante.
void Terminal::cursorRunter(int n) {
  const int alt = cz_;
  cz_ += n;
  if (alt <= unten_ && cz_ > unten_) cz_ = unten_;
  wrapnext_ = false;
  klemmen();
}

void Terminal::cursorAuf(int z, int s) {
  cz_ = z + (origin_ ? oben_ : 0);
  cs_ = s;
  wrapnext_ = false;
  klemmen();
}

void Terminal::speichern() {
  gesp_ = {cz_, cs_, vg_, hg_, attr_, origin_, wrapnext_, g0_, g1_, gl_g1_};
}

void Terminal::wiederherstellen() {
  cz_ = gesp_.z;
  cs_ = gesp_.s;
  vg_ = gesp_.vg;
  hg_ = gesp_.hg;
  attr_ = gesp_.attr;
  origin_ = gesp_.origin;
  wrapnext_ = gesp_.wrapnext;
  g0_ = gesp_.g0;
  g1_ = gesp_.g1;
  gl_g1_ = gesp_.gl_g1;
  klemmen();
}

void Terminal::altBild(bool an, bool loeschen_dabei, bool cursor_mit) {
  if (an == alt_aktiv_) return;
  if (an) {
    if (cursor_mit) {
      speichern();
      gesp_haupt_ = gesp_;
    }
    alt_aktiv_ = true;
    if (loeschen_dabei) loeschenZeilen(0, zeilen_);
  } else {
    alt_aktiv_ = false;
    if (cursor_mit) {
      gesp_ = gesp_haupt_;
      wiederherstellen();
    }
  }
  allesGeaendert();
}

// ---------------------------------------------------------- ESC-Sequenzen

void Terminal::unbekannt(uint8_t ende) {
  stat_.unbekannt++;
  char *d = stat_.letzte_unbekannt;
  int n = 0;
  d[n++] = 'E';
  d[n++] = 'S';
  d[n++] = 'C';
  // Druckbar machen: Bytes ausserhalb 0x20..0x7E (z.B. abgebrochenes UTF-8)
  // erscheinen als '?', damit Konsole und Info-Seite nichts Rohes zeigen.
  auto druckbar = [](char c) { return (c >= 0x20 && c < 0x7F) ? c : '?'; };
  for (int i = 0; i < seq_len_ && n < (int)sizeof(stat_.letzte_unbekannt) - 2; ++i) d[n++] = druckbar(seq_[i]);
  if (seq_len_ == 0 && n < (int)sizeof(stat_.letzte_unbekannt) - 2) d[n++] = druckbar((char)ende);
  d[n] = 0;
}

void Terminal::escEnde(uint8_t b) {
  stat_.sequenzen++;
  if (zwischen_ == '(' || zwischen_ == ')') {
    // Zeichensatz fuer G0/G1: 'B' ASCII, '0' DEC-Grafik, 'A' UK, Rest -> ASCII
    const uint8_t satz = (b == '0' || b == 'A') ? b : 'B';
    if (zwischen_ == '(')
      g0_ = satz;
    else
      g1_ = satz;
    return;
  }
  if (zwischen_ == '#') {
    if (b == '8') {  // DECALN: Bildschirm mit 'E' fuellen
      oben_ = 0;
      unten_ = zeilen_ - 1;
      for (int z = 0; z < zeilen_; ++z)
        for (int s = 0; s < spalten_; ++s) at(z, s) = {'E', FARBE_STD, FARBE_STD, 0};
      cursorAuf(0, 0);
      allesGeaendert();
    }
    // #3/#4/#5/#6 (doppelte Hoehe/Breite) werden ignoriert
    return;
  }
  if (zwischen_ != 0) {
    unbekannt(b);
    return;
  }
  switch (b) {
    case '7':
      speichern();
      break;
    case '8':
      wiederherstellen();
      break;
    case 'D':
      zeilenvorschub();
      wrapnext_ = false;
      break;
    case 'E':
      zeilenvorschub();
      cs_ = 0;
      wrapnext_ = false;
      break;
    case 'M':
      rueckwaerts();
      wrapnext_ = false;
      break;
    case 'H':
      tabs_[cs_] = true;
      break;
    case 'c':
      reset();
      break;
    case 'Z':
      antworte("\x1b[?1;2c");
      break;
    case '=':  // DECKPAM: Ziffernblock sendet Anwendungsfolgen (fuer die BLE-Tastatur)
      block_anw_ = true;
      break;
    case '>':  // DECKPNM
      block_anw_ = false;
      break;
    case '\\':  // ST ohne String
      break;
    default:
      unbekannt(b);
      break;
  }
}

// ---------------------------------------------------------- CSI-Sequenzen

void Terminal::csiEnde(uint8_t b) {
  stat_.sequenzen++;
  const int p1 = param(0, 1);

  if (privat_ == '?' && (b == 'h' || b == 'l')) {
    modus(b == 'h');
    return;
  }
  if (privat_ == '>' && b == 'c') {  // DA2
    antworte("\x1b[>0;10;0c");
    return;
  }
  if (zwischen_ == '!' && b == 'p') {  // DECSTR: Soft-Reset
    origin_ = false;
    autowrap_ = true;
    cursor_an_ = true;
    einfuegen_ = false;
    oben_ = 0;
    unten_ = zeilen_ - 1;
    vg_ = hg_ = FARBE_STD;
    attr_ = 0;
    g0_ = g1_ = 'B';
    gl_g1_ = false;
    speichern();
    return;
  }
  if (zwischen_ == ' ' && b == 'q') return;  // DECSCUSR (Cursorform): ignoriert
  if (privat_ != 0 || zwischen_ != 0) {
    unbekannt(b);
    return;
  }

  switch (b) {
    case 'A':  // CUU
      cursorHoch(p1);
      break;
    case 'B':  // CUD
    case 'e':  // VPR
      cursorRunter(p1);
      break;
    case 'C':  // CUF
    case 'a':  // HPR
      cs_ += p1;
      wrapnext_ = false;
      klemmen();
      break;
    case 'D':  // CUB
      cs_ -= p1;
      wrapnext_ = false;
      klemmen();
      break;
    case 'E':  // CNL = CUD + Zeilenanfang (haelt wie CUD am Rollbereich)
      cursorRunter(p1);
      cs_ = 0;
      break;
    case 'F':  // CPL = CUU + Zeilenanfang
      cursorHoch(p1);
      cs_ = 0;
      break;
    case 'G':  // CHA
    case '`':  // HPA
      cs_ = p1 - 1;
      wrapnext_ = false;
      klemmen();
      break;
    case 'd':  // VPA
      cursorAuf(p1 - 1, cs_);
      break;
    case 'H':  // CUP
    case 'f':  // HVP
      cursorAuf(param(0, 1) - 1, param(1, 1) - 1);
      break;
    case 'J': {  // ED
      const int m = nparams_ > 0 ? params_[0] : 0;
      if (m == 0) {
        loeschen(cz_, cs_, spalten_);
        loeschenZeilen(cz_ + 1, zeilen_);
      } else if (m == 1) {
        loeschenZeilen(0, cz_);
        loeschen(cz_, 0, cs_ + 1);
      } else if (m == 2) {
        loeschenZeilen(0, zeilen_);
      }
      else if (m == 3)  // xterm: Verlauf loeschen, Bild bleibt
        verlaufLoeschen();
      wrapnext_ = false;
      break;
    }
    case 'K': {  // EL
      const int m = nparams_ > 0 ? params_[0] : 0;
      if (m == 0)
        loeschen(cz_, cs_, spalten_);
      else if (m == 1)
        loeschen(cz_, 0, cs_ + 1);
      else if (m == 2)
        loeschen(cz_, 0, spalten_);
      wrapnext_ = false;
      break;
    }
    case '@': {  // ICH
      const int n = p1 > spalten_ - cs_ ? spalten_ - cs_ : p1;
      Zelle *z = &at(cz_, 0);
      memmove(&z[cs_ + n], &z[cs_], sizeof(Zelle) * (spalten_ - cs_ - n));
      loeschen(cz_, cs_, cs_ + n);
      wrapnext_ = false;
      break;
    }
    case 'P': {  // DCH
      const int n = p1 > spalten_ - cs_ ? spalten_ - cs_ : p1;
      Zelle *z = &at(cz_, 0);
      memmove(&z[cs_], &z[cs_ + n], sizeof(Zelle) * (spalten_ - cs_ - n));
      loeschen(cz_, spalten_ - n, spalten_);
      wrapnext_ = false;
      break;
    }
    case 'X':  // ECH
      loeschen(cz_, cs_, cs_ + p1);
      wrapnext_ = false;
      break;
    case 'L':  // IL
      if (cz_ >= oben_ && cz_ <= unten_) {
        runterRollen(cz_, unten_, p1);
        cs_ = 0;
      }
      wrapnext_ = false;
      break;
    case 'M':  // DL
      if (cz_ >= oben_ && cz_ <= unten_) {
        hochRollen(cz_, unten_, p1);
        cs_ = 0;
      }
      wrapnext_ = false;
      break;
    case 'S':  // SU
      hochRollen(oben_, unten_, p1);
      break;
    case 'T':  // SD
      runterRollen(oben_, unten_, p1);
      break;
    case 'b':  // REP
      for (int i = 0; i < p1 && i < spalten_ * zeilen_; ++i) zeichen(letztes_glyph_);
      break;
    case 'I': {  // CHT
      // Mehr als spalten_ Tabs landen ohnehin am rechten Rand; die Grenze
      // verhindert, dass "CSI 999999 I" die Schleife eine Million Mal dreht.
      const int n = p1 < spalten_ ? p1 : spalten_;
      for (int i = 0; i < n; ++i) steuerzeichen(0x09);
      break;
    }
    case 'Z': {  // CBT
      for (int i = 0; i < p1 && cs_ > 0; ++i) {
        cs_--;
        while (cs_ > 0 && !tabs_[cs_]) cs_--;
      }
      wrapnext_ = false;
      break;
    }
    case 'g': {  // TBC
      const int m = nparams_ > 0 ? params_[0] : 0;
      if (m == 0)
        tabs_[cs_] = false;
      else if (m == 3)
        for (int i = 0; i < MAX_SPALTEN; ++i) tabs_[i] = false;
      break;
    }
    case 'm':
      sgr();
      break;
    case 'h':
    case 'l':
      for (int i = 0; i < nparams_; ++i) {
        if (params_[i] == 4) einfuegen_ = (b == 'h');
        if (params_[i] == 20) lnm_ = (b == 'h');
      }
      break;
    case 'r': {  // DECSTBM
      // Wie xterm: eine Unterkante hinter der letzten Zeile wird auf die
      // letzte Zeile begrenzt statt die ganze Sequenz zu verwerfen. Sonst
      // verliert ein Programm, das mit 24 Zeilen rechnet, bei kleinerer
      // Zeilenzahl seinen Rollbereich (Statuszeile rollt mit).
      const int o = param(0, 1) - 1;
      int u = param(1, zeilen_) - 1;
      if (u > zeilen_ - 1) u = zeilen_ - 1;
      if (o < u) {
        oben_ = o;
        unten_ = u;
        cursorAuf(0, 0);
      }
      break;
    }
    case 's':
      speichern();
      break;
    case 'u':
      wiederherstellen();
      break;
    case 'n': {  // DSR
      const int m = nparams_ > 0 ? params_[0] : 0;
      if (m == 5) {
        antworte("\x1b[0n");
      } else if (m == 6) {
        char buf[32];
        snprintf(buf, sizeof(buf), "\x1b[%d;%dR", cz_ - (origin_ ? oben_ : 0) + 1, cs_ + 1);
        antworte(buf);
      }
      break;
    }
    case 'c':  // DA: VT100 mit Advanced Video Option
      if (nparams_ == 0 || params_[0] == 0) antworte("\x1b[?1;2c");
      break;
    case 'x':  // DECREQTPARM
      if (nparams_ == 0 || params_[0] <= 1)
        antworte(nparams_ > 0 && params_[0] == 1 ? "\x1b[3;1;1;120;120;1;0x" : "\x1b[2;1;1;120;120;1;0x");
      break;
    case 'q':  // DECLL (LEDs): nichts anzuzeigen
    case 't':  // Fenstersteuerung (xterm): ignoriert
      break;
    default:
      unbekannt(b);
      break;
  }
}

void Terminal::modus(bool setzen) {
  for (int i = 0; i < (nparams_ > 0 ? nparams_ : 1); ++i) {
    switch (params_[i]) {
      case 2:  // DECANM: "l" schaltet in den VT52-Modus (zurueck mit ESC <)
        if (!setzen) {
          vt52_modus_ = true;
          vt52_grafik_ = false;
          ez_ = EZ::GRUND;
          return;  // weitere Parameter waeren schon VT52 -- wie das Original
        }
        break;
      case 1:  // DECCKM: Cursortasten senden ESC O statt ESC [ (BLE-Tastatur)
        cursor_anw_ = setzen;
        break;
      case 4:   // DECSCLM (weiches Rollen)
      case 8:   // DECARM
      case 12:  // Blinken des Cursors
        break;
      case 3:  // DECCOLM: 132 Spalten gibt es nicht, aber Bild loeschen wie das Original
        loeschenZeilen(0, zeilen_);
        oben_ = 0;
        unten_ = zeilen_ - 1;
        cursorAuf(0, 0);
        break;
      case 5:
        if (scr_invers_ != setzen) allesGeaendert();
        scr_invers_ = setzen;
        break;
      case 6:
        origin_ = setzen;
        cursorAuf(0, 0);
        break;
      case 7:
        autowrap_ = setzen;
        if (!setzen) wrapnext_ = false;
        break;
      case 25:
        cursor_an_ = setzen;
        break;
      case 47:
      case 1047:
        altBild(setzen, setzen && params_[i] == 1047, false);
        break;
      case 1048:
        if (setzen)
          speichern();
        else
          wiederherstellen();
        break;
      case 1049:
        altBild(setzen, true, true);
        break;
      default:
        unbekannt(setzen ? 'h' : 'l');
        break;
    }
  }
}

int Terminal::erweiterteFarbe(int i, uint8_t &f) const {
  f = FARBE_STD;
  if (i + 1 < nparams_ && doppelpunkt_[i + 1]) {
    // Doppelpunkt-Form (ITU T.416): alle folgenden Unterparameter gehoeren
    // zur Farbe. Bei ":2:" kann vor r:g:b eine Farbraum-Kennung stehen
    // (oft leer, "38:2::r:g:b") -- dann sind es 5 statt 4 Unterparameter.
    int k = 0;
    while (i + 1 + k < nparams_ && doppelpunkt_[i + 1 + k]) ++k;
    const int *u = &params_[i + 1];
    if (u[0] == 5 && k >= 2)
      f = farbe256(u[1]);
    else if (u[0] == 2 && k >= 5)
      f = rgbAuf16(u[2], u[3], u[4]);
    else if (u[0] == 2 && k == 4)
      f = rgbAuf16(u[1], u[2], u[3]);
    return k;
  }
  // Semikolon-Form (xterm): feste Anzahl folgender Parameter
  if (i + 2 < nparams_ && params_[i + 1] == 5) {
    f = farbe256(params_[i + 2]);
    return 2;
  }
  if (i + 4 < nparams_ && params_[i + 1] == 2) {
    f = rgbAuf16(params_[i + 2], params_[i + 3], params_[i + 4]);
    return 4;
  }
  return nparams_ - i;  // unvollstaendig: Rest verwerfen
}

void Terminal::sgr() {
  if (nparams_ == 0) {
    vg_ = hg_ = FARBE_STD;
    attr_ = 0;
    return;
  }
  for (int i = 0; i < nparams_; ++i) {
    const int p = params_[i];
    if (p == 0) {
      vg_ = hg_ = FARBE_STD;
      attr_ = 0;
    } else if (p == 1) {
      attr_ |= A_FETT;
    } else if (p == 2) {
      attr_ |= A_HALB;
    } else if (p == 4) {
      attr_ |= A_UNTERSTR;
    } else if (p == 5 || p == 6) {
      attr_ |= A_BLINK;
    } else if (p == 7) {
      attr_ |= A_INVERS;
    } else if (p == 8) {
      attr_ |= A_VERSTECKT;
    } else if (p == 21 || p == 22) {
      attr_ &= ~(A_FETT | A_HALB);
    } else if (p == 24) {
      attr_ &= ~A_UNTERSTR;
    } else if (p == 25) {
      attr_ &= ~A_BLINK;
    } else if (p == 27) {
      attr_ &= ~A_INVERS;
    } else if (p == 28) {
      attr_ &= ~A_VERSTECKT;
    } else if (p >= 30 && p <= 37) {
      vg_ = (uint8_t)(p - 30);
    } else if (p == 39) {
      vg_ = FARBE_STD;
    } else if (p >= 40 && p <= 47) {
      hg_ = (uint8_t)(p - 40);
    } else if (p == 49) {
      hg_ = FARBE_STD;
    } else if (p >= 90 && p <= 97) {
      vg_ = (uint8_t)(p - 90 + 8);
    } else if (p >= 100 && p <= 107) {
      hg_ = (uint8_t)(p - 100 + 8);
    } else if (p == 38 || p == 48) {
      uint8_t f = FARBE_STD;
      i += erweiterteFarbe(i, f);
      if (p == 38)
        vg_ = f;
      else
        hg_ = f;
    }
  }
}

}  // namespace vt

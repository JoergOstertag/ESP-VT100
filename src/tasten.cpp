#include "tasten.h"

#include <string.h>

namespace tasten {

namespace {

// HID-Usage-Codes (Seite 0x07), soweit hier gebraucht
constexpr uint8_t U_A = 0x04, U_Z = 0x1D;
constexpr uint8_t U_1 = 0x1E, U_0 = 0x27;
constexpr uint8_t U_ENTER = 0x28, U_ESC = 0x29, U_RUECK = 0x2A, U_TAB = 0x2B, U_LEER = 0x2C;
constexpr uint8_t U_MINUS = 0x2D, U_SLASH = 0x38;
constexpr uint8_t U_FESTSTELL = 0x39;
constexpr uint8_t U_F1 = 0x3A, U_F12 = 0x45;
constexpr uint8_t U_EINFG = 0x49, U_POS1 = 0x4A, U_BILDAUF = 0x4B, U_ENTF = 0x4C, U_ENDE = 0x4D,
                  U_BILDAB = 0x4E, U_RECHTS = 0x4F, U_LINKS = 0x50, U_RUNTER = 0x51, U_HOCH = 0x52;
constexpr uint8_t U_NUM = 0x53, U_KP_GETEILT = 0x54, U_KP_MAL = 0x55, U_KP_MINUS = 0x56, U_KP_PLUS = 0x57,
                  U_KP_ENTER = 0x58, U_KP_1 = 0x59, U_KP_0 = 0x62, U_KP_KOMMA = 0x63;
constexpr uint8_t U_ISO = 0x64;  // Taste neben links-Shift (DE: < > |)
constexpr uint8_t U_ROLLOVER = 0x01;

// Zeichen je Taste: ohne Umschalt, mit Umschalt, mit AltGr (0 = nichts).
// Index = usage - U_1 fuer 0x1E..0x38; die ISO-Taste 0x64 steht extra.
struct Belegung {
  uint16_t normal, umschalt, altgr;
};

constexpr Belegung DE_ZEICHEN[] = {
    {'1', '!', 0},       {'2', '"', 0xB2},  {'3', 0xA7, 0xB3}, {'4', '$', 0},     {'5', '%', 0},
    {'6', '&', 0},       {'7', '/', '{'},   {'8', '(', '['},   {'9', ')', ']'},   {'0', '=', '}'},
    {0, 0, 0},           {0, 0, 0},         {0, 0, 0},         {0, 0, 0},         {0, 0, 0},  // 0x28..0x2C
    {0xDF, '?', '\\'},   {0xB4, '`', 0},    {0xFC, 0xDC, 0},   {'+', '*', '~'},   {'#', '\'', 0},
    {'#', '\'', 0},      {0xF6, 0xD6, 0},   {0xE4, 0xC4, 0},   {'^', 0xB0, 0},    {',', ';', 0},
    {'.', ':', 0},       {'-', '_', 0},
};
constexpr Belegung DE_ISO = {'<', '>', '|'};

constexpr Belegung US_ZEICHEN[] = {
    {'1', '!', 0},  {'2', '@', 0},  {'3', '#', 0},  {'4', '$', 0},  {'5', '%', 0},
    {'6', '^', 0},  {'7', '&', 0},  {'8', '*', 0},  {'9', '(', 0},  {'0', ')', 0},
    {0, 0, 0},      {0, 0, 0},      {0, 0, 0},      {0, 0, 0},      {0, 0, 0},  // 0x28..0x2C
    {'-', '_', 0},  {'=', '+', 0},  {'[', '{', 0},  {']', '}', 0},  {'\\', '|', 0},
    {'\\', '|', 0}, {';', ':', 0},  {'\'', '"', 0}, {'`', '~', 0},  {',', '<', 0},
    {'.', '>', 0},  {'/', '?', 0},
};
constexpr Belegung US_ISO = {'\\', '|', 0};

static_assert(sizeof(DE_ZEICHEN) / sizeof(DE_ZEICHEN[0]) == U_SLASH - U_1 + 1, "DE-Tabelle");
static_assert(sizeof(US_ZEICHEN) / sizeof(US_ZEICHEN[0]) == U_SLASH - U_1 + 1, "US-Tabelle");

bool istBuchstabe(uint32_t cp) {
  return (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') || (cp >= 0xC0 && cp <= 0xFE && cp != 0xD7 && cp != 0xF7 && cp != 0xDF);
}

uint32_t gross(uint32_t cp) {
  if (cp >= 'a' && cp <= 'z') return cp - 32;
  if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) return cp - 32;
  return cp;
}

uint32_t klein(uint32_t cp) {
  if (cp >= 'A' && cp <= 'Z') return cp + 32;
  if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) return cp + 32;
  return cp;
}

// Code-Punkt nach out schreiben (UTF-8 oder Latin-1); liefert die Laenge.
size_t kodieren(uint32_t cp, bool utf8, char *out) {
  if (cp < 0x80) {
    out[0] = (char)cp;
    return 1;
  }
  if (!utf8) {
    if (cp > 0xFF) return 0;  // z.B. Euro: in Latin-1 nicht vorhanden
    out[0] = (char)cp;
    return 1;
  }
  if (cp < 0x800) {
    out[0] = (char)(0xC0 | (cp >> 6));
    out[1] = (char)(0x80 | (cp & 0x3F));
    return 2;
  }
  out[0] = (char)(0xE0 | (cp >> 12));
  out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
  out[2] = (char)(0x80 | (cp & 0x3F));
  return 3;
}

// xterm-Modifier-Parameter: 1 + Umschalt 1 + Alt 2 + Strg 4
int xtermMod(bool umschalt, bool alt, bool strg) { return 1 + (umschalt ? 1 : 0) + (alt ? 2 : 0) + (strg ? 4 : 0); }

size_t text(char *out, const char *s) {
  const size_t n = strlen(s);
  memcpy(out, s, n);
  return n;
}

// ESC [ A / ESC O A / ESC [ 1 ; m A
size_t buchstabenFolge(char end, int m, bool anwendung, char *out) {
  char b[16];
  if (m > 1) {
    b[0] = 0x1B; b[1] = '['; b[2] = '1'; b[3] = ';';
    b[4] = (char)('0' + m); b[5] = end; b[6] = 0;
  } else {
    b[0] = 0x1B; b[1] = anwendung ? 'O' : '['; b[2] = end; b[3] = 0;
  }
  return text(out, b);
}

// ESC [ n ~ / ESC [ n ; m ~
size_t tildeFolge(int n, int m, char *out) {
  char b[16];
  int i = 0;
  b[i++] = 0x1B;
  b[i++] = '[';
  if (n >= 10) b[i++] = (char)('0' + n / 10);
  b[i++] = (char)('0' + n % 10);
  if (m > 1) {
    b[i++] = ';';
    b[i++] = (char)('0' + m);
  }
  b[i++] = '~';
  b[i] = 0;
  return text(out, b);
}

// Strg + Zeichen wie xterm
int strgZeichen(uint32_t cp) {
  if (cp >= 'a' && cp <= 'z') return (int)(cp - 'a' + 1);
  if (cp >= '@' && cp <= '_') return (int)(cp - '@');  // @ A..Z [ \ ] ^ _
  switch (cp) {
    case ' ': case '2': return 0;
    case '3': return 0x1B;
    case '4': return 0x1C;
    case '5': return 0x1D;
    case '6': return 0x1E;
    case '7': case '/': case '-': return 0x1F;
    case '8': case '?': return 0x7F;
    default: return -1;
  }
}

// Bewegungs- und F-Tasten fuer VT52, ADM-3A, Hazeltine 1500 und Glass-TTY
// (siehe Pfeile in tasten.h). (size_t)-1 = keine solche Taste, normal
// weiter auswerten; 0 = Taste sendet in dieser Emulation nichts.
size_t alteBewegung(uint8_t u, Pfeile p, char *out) {
  // Reihenfolge: hoch, runter, rechts, links, Pos1
  static const char *const VT52[] = {"\x1b" "A", "\x1b" "B", "\x1b" "C", "\x1b" "D", "\x1b" "H"};
  static const char *const ADM3A[] = {"\x0b", "\x0a", "\x0c", "\x08", "\x1e"};
  static const char *const HZ1500[] = {"~\x0c", "~\x0b", "\x10", "\x08", "~\x12"};
  int k;
  switch (u) {
    case U_HOCH: k = 0; break;
    case U_RUNTER: k = 1; break;
    case U_RECHTS: k = 2; break;
    case U_LINKS: k = 3; break;
    case U_POS1: k = 4; break;
    case U_ENTF: out[0] = 0x7F; return 1;
    case U_ENDE: case U_EINFG: case U_BILDAUF: case U_BILDAB: return 0;
    default:
      if (u >= U_F1 && u <= U_F12) {
        if (p == Pfeile::VT52 && u <= U_F1 + 3) {  // PF1..PF4
          const char b[3] = {0x1B, (char)('P' + (u - U_F1)), 0};
          return text(out, b);
        }
        return 0;
      }
      return (size_t)-1;
  }
  switch (p) {
    case Pfeile::VT52: return text(out, VT52[k]);
    case Pfeile::ADM3A: return text(out, ADM3A[k]);
    case Pfeile::HZ1500: return text(out, HZ1500[k]);
    default: return 0;  // KEINE
  }
}

}  // namespace

int blaetterTaste(uint8_t u, uint8_t mod) {
  if (!(mod & (M_LSHIFT | M_RSHIFT)) || (mod & (M_LSTRG | M_RSTRG | M_LALT | M_RALT | M_LGUI | M_RGUI)))
    return 0;
  return u == U_BILDAUF ? +1 : (u == U_BILDAB ? -1 : 0);
}

size_t taste(uint8_t u, uint8_t mod, bool feststell, bool num, const Optionen &opt, char *out) {
  const bool umschalt = mod & (M_LSHIFT | M_RSHIFT);
  const bool strg = mod & (M_LSTRG | M_RSTRG);
  // Auf deutscher Belegung ist die rechte Alt-Taste AltGr, auf US die
  // zweite Alt-Taste.
  const bool altgr = opt.layout == Layout::DE && (mod & M_RALT);
  const bool alt = (mod & M_LALT) || (opt.layout == Layout::US && (mod & M_RALT));
  const int m = xtermMod(umschalt, alt, strg);

  // --- Bewegungs- und F-Tasten der aelteren Emulationen ---
  if (opt.pfeile != Pfeile::VT100) {
    const size_t n = alteBewegung(u, opt.pfeile, out);
    if (n != (size_t)-1) return n;
  }

  // --- Tasten mit fester Folge ---
  switch (u) {
    case U_ENTER:
    case U_KP_ENTER:
      if (u == U_KP_ENTER && num && opt.block_anwendung) return text(out, "\x1bOM");
      {
        size_t n = 0;
        if (alt) out[n++] = 0x1B;
        out[n++] = '\r';
        if (opt.lnm) out[n++] = '\n';
        return n;
      }
    case U_ESC: return text(out, "\x1b");
    case U_RUECK: {
      size_t n = 0;
      if (alt) out[n++] = 0x1B;
      out[n++] = (strg != opt.backspace_bs) ? 0x08 : 0x7F;
      return n;
    }
    case U_TAB: return umschalt ? text(out, "\x1b[Z") : text(out, "\t");
    case U_HOCH: return buchstabenFolge('A', m, opt.cursor_anwendung, out);
    case U_RUNTER: return buchstabenFolge('B', m, opt.cursor_anwendung, out);
    case U_RECHTS: return buchstabenFolge('C', m, opt.cursor_anwendung, out);
    case U_LINKS: return buchstabenFolge('D', m, opt.cursor_anwendung, out);
    case U_POS1: return buchstabenFolge('H', m, opt.cursor_anwendung, out);
    case U_ENDE: return buchstabenFolge('F', m, opt.cursor_anwendung, out);
    case U_EINFG: return tildeFolge(2, m, out);
    case U_ENTF: return tildeFolge(3, m, out);
    case U_BILDAUF: return tildeFolge(5, m, out);
    case U_BILDAB: return tildeFolge(6, m, out);
    default: break;
  }
  if (u >= U_F1 && u <= U_F12) {
    const int f = u - U_F1 + 1;
    if (f <= 4) return buchstabenFolge((char)('P' + f - 1), m, true, out);
    static const uint8_t NUMMER[] = {15, 17, 18, 19, 20, 21, 23, 24};  // F5..F12
    return tildeFolge(NUMMER[f - 5], m, out);
  }

  // --- Ziffernblock ---
  if (u >= U_KP_GETEILT && u <= U_KP_KOMMA) {
    if (!num && u >= U_KP_1) {
      // Ohne Num-Lock: Bewegungstasten wie auf dem Block aufgedruckt
      static const uint8_t ERSATZ[] = {U_ENDE, U_RUNTER, U_BILDAB, U_LINKS, 0,  U_RECHTS,
                                       U_POS1, U_HOCH,   U_BILDAUF, U_EINFG, U_ENTF};
      const uint8_t e = ERSATZ[u - U_KP_1];
      return e ? taste(e, mod, feststell, num, opt, out) : 0;
    }
    if (opt.block_anwendung) {
      static const char ANW[] = "ojmk" "M" "qrstuvwxy" "p" "n";  // ab U_KP_GETEILT
      char b[4] = {0x1B, 'O', ANW[u - U_KP_GETEILT], 0};
      return text(out, b);
    }
    static const char NORMAL[] = "/*-+" "\r" "123456789" "0";
    char c = (u == U_KP_KOMMA) ? (opt.layout == Layout::DE ? ',' : '.') : NORMAL[u - U_KP_GETEILT];
    out[0] = c;
    return 1;
  }

  // --- Zeichentasten ---
  uint32_t cp = 0;
  if (u >= U_A && u <= U_Z) {
    uint8_t b = (uint8_t)('a' + (u - U_A));
    if (opt.layout == Layout::DE) {
      if (b == 'y') b = 'z';
      else if (b == 'z') b = 'y';
    }
    cp = b;
    if (altgr) {
      cp = b == 'q' ? '@' : b == 'e' ? 0x20AC : b == 'm' ? 0xB5 : 0;
    }
  } else if (u == U_LEER) {
    cp = ' ';
  } else if ((u >= U_1 && u <= U_SLASH) || u == U_ISO) {
    const Belegung &b = u == U_ISO ? (opt.layout == Layout::DE ? DE_ISO : US_ISO)
                                    : (opt.layout == Layout::DE ? DE_ZEICHEN : US_ZEICHEN)[u - U_1];
    cp = altgr ? b.altgr : (umschalt ? b.umschalt : b.normal);
    // Feststelltaste: bei Umlauten wie bei Buchstaben
    if (!altgr && feststell && istBuchstabe(b.normal) && b.umschalt == gross(b.normal))
      cp = umschalt ? b.normal : b.umschalt;
  } else {
    return 0;  // Druck, Rollen, Pause, Anwendungstaste, Unbekanntes
  }
  if (cp == 0) return 0;

  // Gross/klein fuer Buchstaben a..z (Umlaute erledigt die Tabelle)
  if (!altgr && cp >= 'a' && cp <= 'z') {
    if (umschalt != feststell) cp = gross(cp);
  }

  size_t n = 0;
  if (alt) out[n++] = 0x1B;
  if (strg && !altgr) {
    const int c = strgZeichen(klein(cp));
    if (c >= 0) {
      out[n++] = (char)c;
      return n;
    }
  }
  const size_t k = kodieren(cp, opt.utf8, out + n);
  return k ? n + k : 0;
}

void Tastatur::bericht(const uint8_t *r, size_t n, uint32_t jetzt, const Optionen &opt, AusgabeFn aus, void *ctx) {
  if (n < 3) return;
  uint8_t neu[6] = {0};
  const size_t anzahl = n - 2 < 6 ? n - 2 : 6;
  for (size_t i = 0; i < anzahl; ++i) {
    if (r[2 + i] == U_ROLLOVER) return;  // zu viele Tasten: Bericht ohne Aussage
    neu[i] = r[2 + i];
  }
  mod_ = r[0];

  for (size_t i = 0; i < 6; ++i) {
    const uint8_t k = neu[i];
    if (k < U_A) continue;
    bool vorher = false;
    for (size_t j = 0; j < 6; ++j) vorher = vorher || gedrueckt_[j] == k;
    if (vorher) continue;
    if (k == U_FESTSTELL) {
      feststell_ = !feststell_;
      ++led_zaehler_;
      continue;
    }
    if (k == U_NUM) {
      num_ = !num_;
      ++led_zaehler_;
      continue;
    }
    wdh_taste_ = k;
    wdh_naechste_ = jetzt + WIEDERHOLUNG_NACH_MS;
    const int bl = opt.blaettern ? blaetterTaste(k, mod_) : 0;
    if (bl) {
      opt.blaettern(bl, ctx);
      continue;
    }
    char b[16];
    const size_t len = taste(k, mod_, feststell_, num_, opt, b);
    if (len) aus(b, len, ctx);
  }

  bool noch = false;
  for (size_t i = 0; i < 6; ++i) noch = noch || (wdh_taste_ != 0 && neu[i] == wdh_taste_);
  if (!noch) wdh_taste_ = 0;
  memcpy(gedrueckt_, neu, sizeof(gedrueckt_));
}

void Tastatur::takt(uint32_t jetzt, const Optionen &opt, AusgabeFn aus, void *ctx) {
  if (wdh_taste_ == 0 || (int32_t)(jetzt - wdh_naechste_) < 0) return;
  const int bl = opt.blaettern ? blaetterTaste(wdh_taste_, mod_) : 0;
  if (bl) {
    opt.blaettern(bl, ctx);
  } else {
    char b[16];
    const size_t len = taste(wdh_taste_, mod_, feststell_, num_, opt, b);
    if (len) aus(b, len, ctx);
  }
  wdh_naechste_ += WIEDERHOLUNG_ALLE_MS;
  // Lange nicht aufgerufen: nicht nachholen, sonst kommt ein Schwall
  if ((int32_t)(jetzt - wdh_naechste_) > (int32_t)WIEDERHOLUNG_ALLE_MS) wdh_naechste_ = jetzt + WIEDERHOLUNG_ALLE_MS;
}

void Tastatur::loslassen() {
  memset(gedrueckt_, 0, sizeof(gedrueckt_));
  mod_ = 0;
  wdh_taste_ = 0;
}

}  // namespace tasten

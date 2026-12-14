// Telnet-Protokoll fuer die Client-Seite -- siehe telnet.h. Arduino-frei.
#include "telnet.h"

#include <string.h>

namespace telnet {

Protokoll::Protokoll() { start("VT100", 80, 24); }

void Protokoll::start(const char *terminaltyp, int spalten, int zeilen) {
  z_ = Z::DATEN;
  sb_len_ = 0;
  letztes_cr_ = false;
  server_echo_ = server_sga_ = server_binaer_ = false;
  wir_sga_ = wir_ttype_ = naws_ = false;
  befehle_ = 0;
  puffer_len_ = 0;
  terminal(terminaltyp, spalten, zeilen);
}

void Protokoll::terminal(const char *terminaltyp, int spalten, int zeilen) {
  strncpy(typ_, terminaltyp, sizeof(typ_) - 1);
  typ_[sizeof(typ_) - 1] = 0;
  spalten_ = spalten;
  zeilen_ = zeilen;
  if (naws_) sendeNaws();
}

// ------------------------------------------------------------ Empfang

void Protokoll::empfange(const uint8_t *p, size_t n) {
  for (size_t i = 0; i < n; ++i) {
    const uint8_t b = p[i];
    switch (z_) {
      case Z::DATEN:
        if (b == IAC) {
          z_ = Z::IAC_;
          break;
        }
        // NVT: "CR NUL" heisst nur Wagenruecklauf -- das NUL faellt weg
        if (letztes_cr_ && b == 0) {
          letztes_cr_ = false;
          break;
        }
        letztes_cr_ = (b == '\r');
        puffer_[puffer_len_++] = b;
        if (puffer_len_ == sizeof(puffer_)) datenAusgeben();
        break;

      case Z::IAC_:
        if (b == IAC) {  // verdoppeltes 0xFF = ein Datenbyte 0xFF
          z_ = Z::DATEN;
          letztes_cr_ = false;
          puffer_[puffer_len_++] = 0xFF;
          if (puffer_len_ == sizeof(puffer_)) datenAusgeben();
        } else if (b >= WILL && b <= DONT) {
          befehl_ = b;
          z_ = Z::OPTION;
        } else if (b == SB) {
          sb_len_ = 0;
          z_ = Z::SB_;
        } else {
          befehle_++;  // NOP, GA, DM, AYT ...: nichts zu tun
          z_ = Z::DATEN;
        }
        break;

      case Z::OPTION:
        befehle_++;
        option(befehl_, b);
        z_ = Z::DATEN;
        break;

      case Z::SB_:
        if (b == IAC)
          z_ = Z::SB_IAC;
        else if (sb_len_ < sizeof(sb_))
          sb_[sb_len_++] = b;  // zu lange Unterverhandlung wird gekuerzt
        break;

      case Z::SB_IAC:
        if (b == SE) {
          befehle_++;
          unterverhandlung();
          z_ = Z::DATEN;
        } else if (b == IAC) {
          if (sb_len_ < sizeof(sb_)) sb_[sb_len_++] = 0xFF;
          z_ = Z::SB_;
        } else {
          z_ = Z::DATEN;  // fehlerhaft: verwerfen
        }
        break;
    }
  }
  datenAusgeben();
}

void Protokoll::datenAusgeben() {
  if (puffer_len_ > 0 && daten_) daten_(puffer_, puffer_len_, daten_ctx_);
  puffer_len_ = 0;
}

// WILL/WONT/DO/DONT des Servers beantworten -- nur bei Zustandswechsel.
void Protokoll::option(uint8_t befehl, uint8_t opt) {
  switch (befehl) {
    case WILL:  // Server bietet an, opt selbst zu tun
      if (opt == OPT_ECHO || opt == OPT_SGA || opt == OPT_BINARY) {
        bool &an = opt == OPT_ECHO ? server_echo_ : (opt == OPT_SGA ? server_sga_ : server_binaer_);
        if (!an) {
          an = true;
          antwort(DO, opt);
        }
      } else {
        antwort(DONT, opt);
      }
      break;
    case WONT:
      if (opt == OPT_ECHO || opt == OPT_SGA || opt == OPT_BINARY) {
        bool &an = opt == OPT_ECHO ? server_echo_ : (opt == OPT_SGA ? server_sga_ : server_binaer_);
        if (an) {
          an = false;
          antwort(DONT, opt);
        }
      }
      break;
    case DO:  // Server bittet uns, opt zu tun
      if (opt == OPT_SGA || opt == OPT_TTYPE || opt == OPT_NAWS) {
        bool &an = opt == OPT_SGA ? wir_sga_ : (opt == OPT_TTYPE ? wir_ttype_ : naws_);
        if (!an) {
          an = true;
          antwort(WILL, opt);
          if (opt == OPT_NAWS) sendeNaws();
        }
      } else {
        antwort(WONT, opt);  // auch BINARY: wir senden als NVT
      }
      break;
    case DONT:
      if (opt == OPT_SGA || opt == OPT_TTYPE || opt == OPT_NAWS) {
        bool &an = opt == OPT_SGA ? wir_sga_ : (opt == OPT_TTYPE ? wir_ttype_ : naws_);
        if (an) {
          an = false;
          antwort(WONT, opt);
        }
      }
      break;
    default:
      break;
  }
}

// IAC SB ... IAC SE: nur "TERMINAL-TYPE SEND" wird beantwortet.
void Protokoll::unterverhandlung() {
  if (sb_len_ >= 2 && sb_[0] == OPT_TTYPE && sb_[1] == TTYPE_SEND && wir_ttype_) {
    uint8_t a[4 + sizeof(typ_) + 2];
    size_t n = 0;
    a[n++] = IAC;
    a[n++] = SB;
    a[n++] = OPT_TTYPE;
    a[n++] = TTYPE_IS;
    for (const char *t = typ_; *t; ++t) a[n++] = (uint8_t)*t;
    a[n++] = IAC;
    a[n++] = SE;
    roh(a, n);
  }
}

void Protokoll::antwort(uint8_t befehl, uint8_t opt) {
  const uint8_t a[3] = {IAC, befehl, opt};
  roh(a, 3);
}

// IAC SB NAWS Breite(16 Bit) Hoehe(16 Bit) IAC SE; 0xFF in den Werten
// wird verdoppelt.
void Protokoll::sendeNaws() {
  uint8_t a[16];
  size_t n = 0;
  a[n++] = IAC;
  a[n++] = SB;
  a[n++] = OPT_NAWS;
  const int werte[2] = {spalten_, zeilen_};
  for (int w : werte) {
    const uint8_t teile[2] = {(uint8_t)(w >> 8), (uint8_t)(w & 0xFF)};
    for (uint8_t t : teile) {
      a[n++] = t;
      if (t == IAC) a[n++] = IAC;
    }
  }
  a[n++] = IAC;
  a[n++] = SE;
  roh(a, n);
}

void Protokoll::roh(const uint8_t *p, size_t n) {
  if (sende_) sende_(p, n, sende_ctx_);
}

// ------------------------------------------------------------- Senden

void Protokoll::sende(const uint8_t *p, size_t n) {
  uint8_t a[64];
  size_t k = 0;
  for (size_t i = 0; i < n; ++i) {
    // Platz fuer die laengste Ersetzung (2 Byte) freihalten
    if (k > sizeof(a) - 2) {
      roh(a, k);
      k = 0;
    }
    const uint8_t b = p[i];
    if (b == IAC) {
      a[k++] = IAC;
      a[k++] = IAC;
    } else if (b == '\r') {
      // NVT: CR nur als "CR LF" oder "CR NUL"; ein folgendes LF bleibt
      a[k++] = '\r';
      if (i + 1 < n && p[i + 1] == '\n') {
        a[k++] = '\n';
        ++i;
      } else {
        a[k++] = 0;
      }
    } else {
      a[k++] = b;
    }
  }
  if (k > 0) roh(a, k);
}

}  // namespace telnet

// Uebersetzung von HID-Tastaturberichten (Boot-Format) in die Bytes, die
// ein VT100/xterm an die Gegenstelle schickt. Arduino-frei und auf dem
// Rechner testbar (test/host/vt100_test.cpp); die Bluetooth-Seite
// (bt_tastatur.cpp) liefert nur die Berichte und die Uhrzeit.
//
// Boot-Format (USB HID 1.11, Anhang B.1): Byte 0 Modifier-Bits, Byte 1
// reserviert, Byte 2..7 bis zu sechs gedrueckte Tasten (HID-Usage-Codes
// der Seite 0x07). Die Tastatur meldet ZUSTAENDE, keine Ereignisse: eine
// Taste gilt als neu gedrueckt, wenn sie im vorigen Bericht fehlte.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace tasten {

enum class Layout : uint8_t { DE, US };

// Modifier-Bits (Byte 0 des Berichts)
constexpr uint8_t M_LSTRG = 0x01, M_LSHIFT = 0x02, M_LALT = 0x04, M_LGUI = 0x08;
constexpr uint8_t M_RSTRG = 0x10, M_RSHIFT = 0x20, M_RALT = 0x40, M_RGUI = 0x80;

// Lokales Blaettern im Verlauf: richtung +1 = Bild auf (zurueck), -1 = Bild ab.
typedef void (*BlaetternFn)(int richtung, void *ctx);

// Welche Folgen die Bewegungstasten senden -- je nach Emulation (die
// Tastaturen der alten Terminals hatten eigene Codes):
//   VT100   ESC [ A / ESC O A, Pos1/Ende/Einfg/Entf/Bild wie xterm
//   VT52    ESC A..D, Pos1 ESC H, F1..F4 ESC P..S (PF1..PF4 des VT52)
//   ADM3A   ^K hoch, ^J runter, ^L rechts, ^H links, Pos1 ^^ (RS)
//   HZ1500  ~^L hoch, ~^K runter, ^P rechts, ^H links, Pos1 ~^R
//   KEINE   Glass-TTY: Bewegungs- und F-Tasten senden nichts
// Bei allen ausser VT100 sendet Entf DEL (7F); Ende, Einfg und Bild auf/ab
// gab es dort nicht (senden nichts, Umschalt+Bild blaettert weiter lokal).
enum class Pfeile : uint8_t { VT100, VT52, ADM3A, HZ1500, KEINE };

// Was vom Terminal abhaengt: Modi, die die Gegenstelle gesetzt hat.
struct Optionen {
  Pfeile pfeile = Pfeile::VT100;
  Layout layout = Layout::DE;
  bool utf8 = true;             // Umlaute als UTF-8, sonst Latin-1
  bool cursor_anwendung = false;  // DECCKM: Cursortasten ESC O A statt ESC [ A
  bool block_anwendung = false;   // DECKPAM: Ziffernblock ESC O p..y
  bool lnm = false;               // Enter sendet CR LF
  bool backspace_bs = false;      // Ruecktaste sendet BS (08) statt DEL (7F);
                                  //   Strg+Ruecktaste sendet jeweils das andere
  // Gesetzt: Umschalt+Bild auf/ab (ohne Strg/Alt) geht hierhin statt an die
  // Gegenstelle (wie xterm). Der ctx ist der von bericht()/takt().
  BlaetternFn blaettern = nullptr;
};

// +1 = Umschalt+Bild auf, -1 = Umschalt+Bild ab, 0 = keine Blaettertaste.
int blaetterTaste(uint8_t usage, uint8_t mod);

// Wiederholung, wie sie ein PC-Tastaturtreiber macht (die Tastatur selbst
// wiederholt nicht, sie meldet nur "noch gedrueckt").
constexpr uint32_t WIEDERHOLUNG_NACH_MS = 500;
constexpr uint32_t WIEDERHOLUNG_ALLE_MS = 33;

typedef void (*AusgabeFn)(const char *daten, size_t laenge, void *ctx);

// Bytes einer einzelnen Taste. Liefert die Laenge (0 = Taste erzeugt
// nichts, z.B. Shift allein oder Druck). out braucht 16 Byte.
size_t taste(uint8_t usage, uint8_t mod, bool feststell, bool num, const Optionen &opt, char *out);

class Tastatur {
 public:
  // Einen Bericht auswerten (n >= 3; kuerzere werden ignoriert). Jede neu
  // gedrueckte Taste geht als Bytefolge an aus.
  void bericht(const uint8_t *r, size_t n, uint32_t jetzt_ms, const Optionen &opt, AusgabeFn aus, void *ctx);
  // Regelmaessig aufrufen: wiederholt die zuletzt gedrueckte Taste.
  void takt(uint32_t jetzt_ms, const Optionen &opt, AusgabeFn aus, void *ctx);
  // Verbindung weg: alles loslassen.
  void loslassen();

  bool feststell() const { return feststell_; }
  bool num() const { return num_; }
  // Bits fuer den LED-Ausgabebericht: 0x01 Num, 0x02 Feststell
  uint8_t leds() const { return (uint8_t)((num_ ? 0x01 : 0) | (feststell_ ? 0x02 : 0)); }
  // Wechselt bei jeder Aenderung der LED-Bits (Umschaltung durch Feststell/Num)
  uint32_t ledZaehler() const { return led_zaehler_; }

 private:
  uint8_t gedrueckt_[6] = {0};
  uint8_t mod_ = 0;
  uint8_t wdh_taste_ = 0;  // 0 = keine Wiederholung
  uint32_t wdh_naechste_ = 0;
  bool feststell_ = false;
  bool num_ = true;
  uint32_t led_zaehler_ = 0;
};

}  // namespace tasten

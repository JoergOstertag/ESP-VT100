// Einstellungen des Terminals, im NVS (Preferences, Namensraum "vt100").
#pragma once

#include <stdint.h>

struct Einstellungen {
  uint32_t baud;
  char format[4];  // "8N1", "7E1", ...
  uint8_t zeilen;  // 10..40
  bool utf8;
  uint8_t helligkeit;  // Prozent
  bool layout_us;      // BLE-Tastatur: US-Belegung statt deutscher
  bool xonxoff;        // Software-Handshake XON/XOFF in beide Richtungen
  bool echo;           // lokales Echo: Eingaben auch selbst anzeigen
  bool enter_crlf;     // Enter sendet CR LF statt CR
  bool lf_cr;          // LF im Empfang wirkt als CR LF
  bool bs_08;          // Ruecktaste sendet BS (08) statt DEL (7F)
};

extern Einstellungen g_einst;

void einstellungenLaden();
void einstellungenSpeichern();
// Format pruefen; liefert die SERIAL_xxx-Konstante oder 0 bei ungueltig.
uint32_t einstellungenFormatCode(const char *format);

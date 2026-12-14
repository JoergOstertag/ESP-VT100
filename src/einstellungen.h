// Einstellungen des Terminals, im NVS (Preferences, Namensraum "vt100").
#pragma once

#include <stddef.h>
#include <stdint.h>

struct Einstellungen {
  uint32_t baud;
  char format[4];  // "8N1", "7E1", ...
  uint8_t zeilen;  // 10..40
  bool utf8;
  uint8_t helligkeit;  // Prozent
  uint8_t emulation;   // vt::Emulation als Zahl (Vorgabe VT100)

  // Netz (seit 0.4.0). Zugangsdaten stehen nur im NVS des Boards, nie im
  // Quelltext: leer = kein WLAN-Netz eingetragen -> eigener Zugangspunkt.
  char wlan_ssid[33];      // 802.11: hoechstens 32 Zeichen
  char wlan_pw[65];        // WPA2: 8..63 Zeichen (64 = Hex-Schluessel)
  char ap_pw[17];          // Zugangspunkt; beim ersten Start zufaellig erzeugt
  char telnet_host[64];    // IP-Adresse oder Name des Telnet-Servers
  uint16_t telnet_port;    // 1..65535, Vorgabe 23
  bool telnet_auto;        // nach dem Start (und nach Abbruch) verbinden
};

extern Einstellungen g_einst;

void einstellungenLaden();
void einstellungenSpeichern();
// Format pruefen; liefert die SERIAL_xxx-Konstante oder 0 bei ungueltig.
uint32_t einstellungenFormatCode(const char *format);
// Text sicher in ein Feld der Einstellungen kopieren (abgeschnitten, immer
// mit Nullbyte abgeschlossen).
void einstellungenText(char *ziel, size_t groesse, const char *quelle);
// Telnet-Ziel pruefen: Name/IP aus Buchstaben, Ziffern, '.', '-', ':'
// (IPv6) und '_' mit 1..63 Zeichen.
bool einstellungenHostGueltig(const char *host);

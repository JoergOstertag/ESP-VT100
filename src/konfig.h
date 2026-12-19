// Die Terminal-Einstellungen als EINE Liste fuer die Einstellungsseite auf
// dem Display, den Konsolenbefehl "einst" und die Weboberflaeche: Name,
// aktueller Wert als Text, Schritt vor/zurueck. Jede Aenderung wirkt sofort
// (UART neu oeffnen, Bild neu aufbauen ...) und wird im NVS gespeichert.
#pragma once

#include <stddef.h>

int konfigAnzahl();
const char *konfigName(int i);     // "Baudrate", "Handshake", ...
const char *konfigKurz(int i);     // Kennung fuer Konsole/Web: "baud", "handshake", ...
void konfigWert(int i, char *buf, size_t n);  // "115200", "XON/XOFF", ...
// richtung +1 = naechster Wert, -1 = voriger (zyklisch). Liefert false bei
// ungueltigem Index.
bool konfigSchritt(int i, int richtung);
// Wert als Text setzen ("9600", "an", "xon", ...); nullptr = gesetzt, sonst
// Fehlertext mit den erlaubten Werten.
const char *konfigSetzen(int i, const char *wert);
int konfigSuchen(const char *kurz);  // -1 = gibt es nicht
// Nach einer Aenderung, die alle Einstellungen betrifft (Laden): Terminal,
// UART und Anzeige auf g_einst bringen.
void konfigAnwenden();

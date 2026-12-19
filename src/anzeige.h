// Darstellung des Terminals auf dem JC3248W535C (Arduino_GFX, Framebuffer
// im PSRAM, 480x320 quer). Zeichnet nur geaenderte Zeilen neu und
// uebertraegt das Bild hoechstens alle VT_FLUSH_MS. Neben dem Terminal gibt
// es Seiten, die per Wischen erreichbar sind.
#pragma once

#include <stdint.h>

#include "vt100.h"

// Reihenfolge = Reihenfolge beim Wischen nach links
enum class Seite : uint8_t { TERMINAL, INFO, EINST, WLAN, STECKER, ANZAHL };

void anzeigeInit(uint8_t helligkeit_prozent);
void anzeigeHelligkeit(uint8_t prozent);
// Im loop() aufrufen: zeichnet, was sich geaendert hat, samt Cursor.
void anzeigeZeichnen(vt::Terminal &t);
// Neue Zeilenzahl o.ae.: alles neu zeichnen (Rand loeschen).
void anzeigeAllesNeu(vt::Terminal &t);
// Sichtbare Klingel (BEL)
void anzeigeKlingel();

void anzeigeSeite(Seite s);
Seite anzeigeSeite();
// schritt = +1 naechste, -1 vorige Seite (im Kreis)
void anzeigeSeiteWeiter(int schritt);
const char *anzeigeSeitenName(Seite s);
// Info-Seite: liegt (x,y) auf dem Knopf "Tastatur koppeln"?
bool anzeigeKoppelnKnopf(int16_t x, int16_t y);
// Einstellungsseite: Tippen auf < oder > einer Zeile aendert den Wert.
// true = Tippen lag auf der Einstellungsseite (auch neben den Knoepfen).
bool anzeigeEinstTipp(int16_t x, int16_t y);

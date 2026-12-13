// Darstellung des Terminals auf dem JC3248W535C (Arduino_GFX, Framebuffer
// im PSRAM, 480x320 quer). Zeichnet nur geaenderte Zeilen neu und
// uebertraegt das Bild hoechstens alle VT_FLUSH_MS.
#pragma once

#include <stdint.h>

#include "vt100.h"

// Liefert je Aufruf eine Zeile der Info-Seite (gleiche Quelle wie die
// Konsole, siehe info.h).
void anzeigeInit(uint8_t helligkeit_prozent);
void anzeigeHelligkeit(uint8_t prozent);
// Im loop() aufrufen: zeichnet, was sich geaendert hat, samt Cursor.
void anzeigeZeichnen(vt::Terminal &t);
// Neue Zeilenzahl o.ae.: alles neu zeichnen (Rand loeschen).
void anzeigeAllesNeu(vt::Terminal &t);
// Sichtbare Klingel (BEL)
void anzeigeKlingel();
// Info-Seite statt Terminal zeigen / zurueck
void anzeigeInfo(bool an);
bool anzeigeInfoAktiv();

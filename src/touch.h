// Touch (AXS15231B ueber I2C) und BOOT-Taster. Die Terminal-Eingabe kommt
// nicht vom Touch; er waehlt die Seite und blaettert im Verlauf.
#pragma once

#include <stdint.h>

// WISCH_RUNTER = Finger von oben nach unten, WISCH_HOCH = von unten nach oben
enum class TouchEreignis { NICHTS, TIPPEN, WISCH_LINKS, WISCH_RECHTS, WISCH_HOCH, WISCH_RUNTER, TASTE };

void touchInit();
// Liefert das Ereignis seit dem letzten Aufruf (beim Loslassen ausgewertet).
TouchEreignis touchEreignis();
// Ort des letzten TIPPEN (Querformat, 0..479 / 0..319)
void touchTippOrt(int16_t &x, int16_t &y);

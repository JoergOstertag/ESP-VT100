// Touch (AXS15231B ueber I2C) und BOOT-Taster. Die Terminal-Eingabe kommt
// nicht vom Touch; er waehlt nur die Seite.
#pragma once

enum class TouchEreignis { NICHTS, TIPPEN, WISCH_LINKS, WISCH_RECHTS, TASTE };

void touchInit();
// Liefert das Ereignis seit dem letzten Aufruf (beim Loslassen ausgewertet).
TouchEreignis touchEreignis();

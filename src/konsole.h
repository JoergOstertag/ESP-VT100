// Serielle Konsole ueber natives USB (Serial = HWCDC): Befehle als ganzes
// Wort mit CR, leeres CR = Hilfe. Im Modus "tastatur" gehen alle Bytes
// unveraendert an die Terminal-Schnittstelle, bis Strg-] kommt.
#pragma once

void konsoleLoop();
void konsoleHilfe();
void konsoleInfo();

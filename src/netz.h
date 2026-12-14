// Netz: WLAN (Station oder eigener Zugangspunkt), Konfigurationsseite im
// Browser (Port 80) und Telnet-Client (TCP). Solange eine Telnet-Verbindung
// steht, ist sie die Quelle des Terminals: Daten vom Server erscheinen auf
// dem Display, Tastatur und Terminal-Antworten gehen an den Server; was am
// UART ankommt, wird gezaehlt und verworfen.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "vt100.h"

// Einmal in setup(), nach einstellungenLaden()
void netzStart();
// Jede loop()-Runde: WLAN-Zustand, Webseite, Telnet-Daten (hoechstens max
// Bytes an das Terminal, wie uartPumpe)
void netzLoop(vt::Terminal &t, size_t max);
// WLAN mit den aktuellen Einstellungen neu aufbauen (nach Aenderung)
void netzWlanNeu();

// Telnet zum eingetragenen Ziel (g_einst.telnet_host/-port) aufbauen.
// Kehrt sofort zurueck; das Ergebnis erscheint im Terminal und in "info".
void telnetVerbinden();
// Verbindung beenden; das automatische Wiederverbinden pausiert bis zum
// naechsten telnetVerbinden() oder Neustart.
void telnetTrennen();
// true, solange eine Verbindung steht (dann ist Telnet die Quelle)
bool telnetVerbunden();

// Bytes vom Terminal (Antworten) oder von der Tastatur an die aktive
// Quelle: Telnet-Server, sonst UART. tastatur = getippte Zeichen: die zeigt
// das Terminal bei Telnet selbst an, wenn der Server nicht echot.
void terminalSenden(const uint8_t *p, size_t n, bool tastatur = false);

// Zeilen fuer info, Info-Seite und Webseite. ap_passwort: das Passwort des
// Zugangspunkts mit ausgeben (Display/Konsole ja, Webseite nein).
typedef void (*NetzAusgabe)(const char *zeile, void *ctx);
void netzInfo(NetzAusgabe aus, void *ctx, bool ap_passwort);

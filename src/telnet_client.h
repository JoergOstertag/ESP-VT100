// Telnet-Client (TCP) als zweite Quelle des Terminals. Solange eine
// Verbindung steht, erscheinen die Daten des Servers auf dem Display;
// uartSenden()/uartEingabe() (Terminal-Antworten, BLE-Tastatur, Konsole,
// Web) gehen an den Server, und was am UART ankommt, wird gezaehlt und
// verworfen. Das Protokoll selbst (IAC, Optionsverhandlung) steht
// Arduino-frei in telnet.cpp; das WLAN kommt aus net.cpp.
//
// Ziel (Host/IP und Port) und "automatisch verbinden" stehen in g_einst
// und sind ueber Konsole ("telnet ...") und Weboberflaeche (Startseite,
// Abschnitt Telnet) einstellbar.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "vt100.h"

// Einmal in setup(), nach einstellungenLaden()
void telnetStart();
// Jede loop()-Runde: Aufbau abschliessen, hoechstens max Bytes vom Server an
// das Terminal, Abbruch erkennen, automatisch wieder verbinden.
void telnetLoop(vt::Terminal &t, size_t max);

// Zum eingetragenen Ziel (g_einst.telnet_host/-port) verbinden. Kehrt
// sofort zurueck: der Aufbau laeuft in einem eigenen Task, das Ergebnis
// erscheint im Terminal ("[Telnet: ...]") und bei "info".
void telnetVerbinden();
// Verbindung beenden; das automatische Wiederverbinden pausiert bis zum
// naechsten telnetVerbinden() oder Neustart.
void telnetTrennen();
// true, solange eine Verbindung steht (dann ist Telnet die Quelle)
bool telnetVerbunden();
// Nutzdaten an den Server (IAC verdoppelt, CR als CR NUL)
void telnetSenden(const uint8_t *p, size_t n);
// Verbunden und der Server echot nicht selbst: Eingaben lokal anzeigen
bool telnetLokalesEcho();

// Eine Zeile Zustand fuer info, Info-Seite und Weboberflaeche
void telnetZustand(char *buf, size_t n);

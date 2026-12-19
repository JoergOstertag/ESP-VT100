// Die serielle Schnittstelle des Terminals (UART1 auf VT_UART_RX/TX_PIN).
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "vt100.h"

struct UartStatistik {
  uint32_t rx, tx;
  uint32_t ueberlauf, rahmen, paritaet, unterbrechung;
  uint32_t verworfen;  // Ausgabe verworfen: Gegenstelle zu lange angehalten (XOFF)
  uint32_t telnet_verworfen;  // empfangen, waehrend Telnet die Quelle war
};

// (Neu) oeffnen mit den Werten aus g_einst.
void uartStart();
// Bis zu max Bytes vom UART in das Terminal geben; liefert die Anzahl.
size_t uartPumpe(vt::Terminal &t, size_t max);
// Bis zu max Bytes lesen und verwerfen (Telnet ist gerade die Quelle):
// der Puffer laeuft nicht voll, und nach dem Trennen erscheint kein Rest.
size_t uartVerwerfen(size_t max);
// Antworten des Terminals (DA, Cursorposition) und alles, was nicht
// eingetippt wurde. Mit XON/XOFF und angehaltener Gegenstelle landet es in
// einem Zwischenpuffer (2 KB), bis XON kommt. Steht eine Telnet-Verbindung,
// geht beides (uartSenden und uartEingabe) stattdessen an den Server.
void uartSenden(const uint8_t *p, size_t n);
// Eingetipptes (BLE-Tastatur, Konsole "tastatur"/"senden", Web): wie
// uartSenden, zeigt es bei lokalem Echo aber auch selbst an.
void uartEingabe(const uint8_t *p, size_t n);
// Gegenstelle hat XOFF geschickt und noch kein XON
bool uartAngehalten();
// Wir haben XOFF geschickt (Empfangspuffer fast voll)
bool uartWirHaltenAn();
const UartStatistik &uartStatistik();
// Empfangene Bytes lesbar auf der USB-Konsole mitschreiben
void uartMitlesen(bool an);
bool uartMitlesenAktiv();

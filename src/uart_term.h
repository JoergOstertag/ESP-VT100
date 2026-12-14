// Die serielle Schnittstelle des Terminals (UART1 auf VT_UART_RX/TX_PIN).
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "vt100.h"

struct UartStatistik {
  uint32_t rx, tx;
  uint32_t ueberlauf, rahmen, paritaet, unterbrechung;
  uint32_t verworfen;  // empfangen, waehrend Telnet die Quelle war
};

// (Neu) oeffnen mit den Werten aus g_einst.
void uartStart();
// Bis zu max Bytes vom UART in das Terminal geben; liefert die Anzahl.
size_t uartPumpe(vt::Terminal &t, size_t max);
// Bis zu max Bytes lesen und verwerfen (Telnet ist gerade die Quelle):
// der Puffer laeuft nicht voll, und nach dem Trennen erscheint kein Rest.
size_t uartVerwerfen(size_t max);
void uartSenden(const uint8_t *p, size_t n);
const UartStatistik &uartStatistik();
// Empfangene Bytes lesbar auf der USB-Konsole mitschreiben
void uartMitlesen(bool an);
bool uartMitlesenAktiv();

#include "uart_term.h"

#include <Arduino.h>

#include "config.h"
#include "einstellungen.h"

namespace {

HardwareSerial VtUart(1);
UartStatistik s_stat{};
bool s_mitlesen = false;
bool s_offen = false;

// Laeuft im UART-Ereignis-Task, nicht in loop(): nur zaehlen.
void fehler(hardwareSerial_error_t e) {
  switch (e) {
    case UART_BUFFER_FULL_ERROR:
    case UART_FIFO_OVF_ERROR:
      s_stat.ueberlauf++;
      break;
    case UART_FRAME_ERROR:
      s_stat.rahmen++;
      break;
    case UART_PARITY_ERROR:
      s_stat.paritaet++;
      break;
    case UART_BREAK_ERROR:
      s_stat.unterbrechung++;
      break;
    default:
      break;
  }
}

void mitschreiben(const uint8_t *p, size_t n) {
  char buf[8];
  for (size_t i = 0; i < n; ++i) {
    const uint8_t b = p[i];
    if (b == 0x1B) {
      Serial.print("<ESC>");
    } else if (b == '\n') {
      Serial.print("<LF>\r\n");
    } else if (b == '\r') {
      Serial.print("<CR>");
    } else if (b < 0x20 || b == 0x7F) {
      snprintf(buf, sizeof(buf), "<%02X>", b);
      Serial.print(buf);
    } else {
      Serial.write(b);  // UTF-8-Folgen laufen unveraendert durch
    }
  }
}

}  // namespace

void uartStart() {
  if (s_offen) VtUart.end();
  uint32_t code = einstellungenFormatCode(g_einst.format);
  if (code == 0) code = SERIAL_8N1;
  VtUart.setRxBufferSize(VT_UART_PUFFER);
  VtUart.begin(g_einst.baud, code, VT_UART_RX_PIN, VT_UART_TX_PIN);
  VtUart.onReceiveError(fehler);
  s_offen = true;
  Serial.printf("[uart] %lu Baud %s, RX GPIO%d, TX GPIO%d\r\n", (unsigned long)g_einst.baud,
                g_einst.format, VT_UART_RX_PIN, VT_UART_TX_PIN);
}

size_t uartPumpe(vt::Terminal &t, size_t max) {
  uint8_t buf[256];
  size_t gesamt = 0;
  while (gesamt < max) {
    const int verf = VtUart.available();
    if (verf <= 0) break;
    size_t n = (size_t)verf;
    if (n > sizeof(buf)) n = sizeof(buf);
    if (n > max - gesamt) n = max - gesamt;
    n = VtUart.read(buf, n);
    if (n == 0) break;
    t.feed(buf, n);
    if (s_mitlesen) mitschreiben(buf, n);
    gesamt += n;
  }
  s_stat.rx += gesamt;
  return gesamt;
}

size_t uartVerwerfen(size_t max) {
  uint8_t buf[256];
  size_t gesamt = 0;
  while (gesamt < max) {
    const int verf = VtUart.available();
    if (verf <= 0) break;
    size_t n = (size_t)verf;
    if (n > sizeof(buf)) n = sizeof(buf);
    if (n > max - gesamt) n = max - gesamt;
    n = VtUart.read(buf, n);
    if (n == 0) break;
    gesamt += n;
  }
  s_stat.rx += gesamt;
  s_stat.verworfen += gesamt;
  return gesamt;
}

void uartSenden(const uint8_t *p, size_t n) {
  VtUart.write(p, n);
  s_stat.tx += n;
}

const UartStatistik &uartStatistik() { return s_stat; }
void uartMitlesen(bool an) { s_mitlesen = an; }
bool uartMitlesenAktiv() { return s_mitlesen; }

#include "uart_term.h"

#include <Arduino.h>

#include "config.h"
#include "einstellungen.h"
#include "info.h"
#include "telnet_client.h"

namespace {

HardwareSerial VtUart(1);
UartStatistik s_stat{};
bool s_mitlesen = false;
bool s_offen = false;

constexpr uint8_t XON = 0x11, XOFF = 0x13;
// XOFF bei 3/4 Fuellstand, XON wieder unter 1/4 (bei 16 KB Puffer)
constexpr int XOFF_AB = VT_UART_PUFFER * 3 / 4;
constexpr int XON_UNTER = VT_UART_PUFFER / 4;
bool s_angehalten = false;  // Gegenstelle hat XOFF geschickt
bool s_wir_halten = false;  // wir haben XOFF geschickt
uint8_t s_warte[2048];      // Ausgabe, waehrend die Gegenstelle anhaelt
size_t s_warte_n = 0;

void schreiben(const uint8_t *p, size_t n) {
  VtUart.write(p, n);
  s_stat.tx += n;
}

void warteschlangeLeeren() {
  if (s_angehalten || s_warte_n == 0) return;
  schreiben(s_warte, s_warte_n);
  s_warte_n = 0;
}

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
  s_angehalten = s_wir_halten = false;
  s_warte_n = 0;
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
    if (g_einst.xonxoff) {
      // XON/XOFF der Gegenstelle herausnehmen und auswerten
      size_t m = 0;
      for (size_t i = 0; i < n; ++i) {
        if (buf[i] == XOFF)
          s_angehalten = true;
        else if (buf[i] == XON)
          s_angehalten = false;
        else
          buf[m++] = buf[i];
      }
      // Die herausgenommenen Bytes zaehlen fuer das Budget dieser Runde;
      // in s_stat.rx gehen sie unten ueber "gesamt" ein (nur einmal).
      gesamt += n - m;
      n = m;
    }
    t.feed(buf, n);
    if (s_mitlesen) mitschreiben(buf, n);
    gesamt += n;
  }
  s_stat.rx += gesamt;
  if (!g_einst.xonxoff) {
    s_angehalten = false;
    if (s_wir_halten) {
      s_wir_halten = false;
      schreiben(&XON, 1);
    }
  } else {
    // Empfangsseite: Gegenstelle bremsen, bevor der Puffer ueberlaeuft
    const int fuell = VtUart.available();
    if (!s_wir_halten && fuell >= XOFF_AB) {
      s_wir_halten = true;
      schreiben(&XOFF, 1);
    } else if (s_wir_halten && fuell < XON_UNTER) {
      s_wir_halten = false;
      schreiben(&XON, 1);
    }
  }
  warteschlangeLeeren();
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
  s_stat.telnet_verworfen += gesamt;
  return gesamt;
}

void uartSenden(const uint8_t *p, size_t n) {
  if (telnetVerbunden()) {
    telnetSenden(p, n);
    return;
  }
  if (!(g_einst.xonxoff && s_angehalten) && s_warte_n == 0) {
    schreiben(p, n);
    return;
  }
  // Angehalten: zwischenspeichern; laeuft der Puffer voll, gehen die
  // aeltesten Bytes NICHT verloren, sondern die neuen (gezaehlt).
  const size_t frei = sizeof(s_warte) - s_warte_n;
  const size_t k = n < frei ? n : frei;
  memcpy(s_warte + s_warte_n, p, k);
  s_warte_n += k;
  s_stat.verworfen += n - k;
}

void uartEingabe(const uint8_t *p, size_t n) {
  // Lokales Echo nach Einstellung; bei Telnet ausserdem, wenn der Server
  // nicht selbst echot (NVT-Regel, siehe telnet_client.cpp)
  if (g_einst.echo || telnetLokalesEcho()) g_term.feed(p, n);
  uartSenden(p, n);
}

bool uartAngehalten() { return g_einst.xonxoff && s_angehalten; }
bool uartWirHaltenAn() { return s_wir_halten; }

const UartStatistik &uartStatistik() { return s_stat; }
void uartMitlesen(bool an) { s_mitlesen = an; }
bool uartMitlesenAktiv() { return s_mitlesen; }

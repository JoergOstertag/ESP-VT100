// ESP-VT100: VT100-Terminal auf dem JC3248W535C. Was am UART-Stecker
// ankommt, wird dargestellt; Antworten des Terminals (DA, Cursorposition)
// gehen auf demselben UART zurueck. Alternativ ist eine Telnet-Verbindung
// ueber WLAN die Quelle (netz.cpp). Bedienung ueber die USB-Konsole und
// die Konfigurationsseite im Browser.
#include <Arduino.h>

#include "anzeige.h"
#include "board_info.h"
#include "config.h"
#include "einstellungen.h"
#include "info.h"
#include "konsole.h"
#include "netz.h"
#include "touch.h"
#include "uart_term.h"

vt::Terminal g_term;

namespace {

// Antworten des Terminals an die aktive Quelle (UART oder Telnet)
void antwort(const char *d, size_t n, void *) { terminalSenden(reinterpret_cast<const uint8_t *>(d), n); }
void klingel(void *) { anzeigeKlingel(); }

}  // namespace

void setup() {
  Serial.begin(115200);
  // Kurz auf einen geoeffneten USB-Port warten, damit die Startmeldung
  // nicht ins Leere geht -- ohne Rechner laeuft es nach 1,5 s weiter.
  const uint32_t start = millis();
  while (!Serial && millis() - start < 1500) delay(10);

  Serial.print("\r\nIO-Pins:\r\n");
  for (int i = 0; i < BOARD_PIN_ANZAHL; ++i)
    Serial.printf("  %-18s -> Pin %d (GPIO%d)\r\n", BOARD_PINS[i].funktion, BOARD_PINS[i].gpio, BOARD_PINS[i].gpio);
  Serial.printf("Projekt: %s, Ver: %s (%s), Board: %s\r\n", FW_NAME, FW_VERSION, __DATE__, BOARD_NAME);

  einstellungenLaden();
  g_term.groesse(VT_SPALTEN, g_einst.zeilen);
  g_term.emulation((vt::Emulation)g_einst.emulation);
  g_term.utf8(g_einst.utf8);
  g_term.antwortRueckruf(antwort, nullptr);
  g_term.klingelRueckruf(klingel, nullptr);

  anzeigeInit(g_einst.helligkeit);
  touchInit();
  uartStart();
  netzStart();

  // Startzeilen auf dem Display. Fett nur beim VT100: die aelteren
  // Emulationen kennen "ESC [ 1 m" nicht und zeigten es als Text.
  const bool vt100 = g_term.emulation() == vt::Emulation::VT100;
  char kopf[200];
  snprintf(kopf, sizeof(kopf),
           "%s" FW_NAME " " FW_VERSION "%s  %s, UART %lu %s (RX GPIO%d, TX GPIO%d)  %dx%d\r\n"
           "Wischen: Info/Stecker. Bedienung: USB-Konsole \"help\", http://" NETZ_HOSTNAME ".local/\r\n\r\n",
           vt100 ? "\x1b[1m" : "", vt100 ? "\x1b[0m" : "", vt::EMULATIONEN[(int)g_term.emulation()].name,
           (unsigned long)g_einst.baud, g_einst.format, VT_UART_RX_PIN, VT_UART_TX_PIN, g_term.spalten(),
           g_term.zeilen());
  g_term.feed(kopf);

  konsoleInfo();
  konsoleHilfe();
}

void loop() {
  konsoleLoop();
  // Hoechstens 4 KB je Runde, damit Konsole, Touch und Bildaufbau
  // auch bei Dauerempfang drankommen.
  // Quelle: Telnet, solange verbunden (der UART wird dann geleert und
  // gezaehlt), sonst der UART.
  netzLoop(g_term, 4096);
  if (telnetVerbunden())
    uartVerwerfen(4096);
  else
    uartPumpe(g_term, 4096);
  // Wischen nach links = naechste Seite (Terminal -> Info -> Stecker),
  // nach rechts = vorige; Antippen: vom Terminal zur Info-Seite, von jeder
  // anderen Seite zurueck zum Terminal; BOOT-Taste = naechste Seite.
  switch (touchEreignis()) {
    case TouchEreignis::WISCH_LINKS:
    case TouchEreignis::TASTE:
      anzeigeSeiteWeiter(+1);
      break;
    case TouchEreignis::WISCH_RECHTS:
      anzeigeSeiteWeiter(-1);
      break;
    case TouchEreignis::TIPPEN:
      anzeigeSeite(anzeigeSeite() == Seite::TERMINAL ? Seite::INFO : Seite::TERMINAL);
      break;
    default:
      break;
  }
  anzeigeZeichnen(g_term);
}

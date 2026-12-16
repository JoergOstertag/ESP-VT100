// ESP-Terminal: VT100-Terminal auf dem JC3248W535C. Was am UART-Stecker
// ankommt, wird dargestellt; Antworten des Terminals (DA, Cursorposition)
// gehen auf demselben UART zurueck. Bedienung ueber USB-Konsole,
// BLE-Tastatur und Weboberflaeche (WLAN, OTA).
#include <Arduino.h>
#include <emb_coredump.h>
#include <emb_dnsrev.h>
#include <emb_log.h>
#include <emb_ota.h>
#include <emb_sysinfo.h>

#include "anzeige.h"
#include "board_info.h"
#include "bt_tastatur.h"
#include "config.h"
#include "einstellungen.h"
#include "info.h"
#include "konfig.h"
#include "konsole.h"
#include "net.h"
#include "touch.h"
#include "uart_term.h"
#include "web.h"

vt::Terminal g_term;

namespace {

void antwort(const char *d, size_t n, void *) { uartSenden(reinterpret_cast<const uint8_t *>(d), n); }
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
  konfigAnwenden();
  g_term.antwortRueckruf(antwort, nullptr);
  g_term.klingelRueckruf(klingel, nullptr);
  // Verlauf im PSRAM (VT_VERLAUF_ZEILEN x 80 Zellen x 4 Byte)
  if (void *p = ps_malloc(sizeof(vt::Zelle) * vt::MAX_SPALTEN * VT_VERLAUF_ZEILEN))
    g_term.verlaufPuffer(static_cast<vt::Zelle *>(p), VT_VERLAUF_ZEILEN);
  else
    Serial.print("[vt] kein PSRAM fuer den Verlauf -- Zurueckblaettern aus\r\n");

  anzeigeInit(g_einst.helligkeit);
  touchInit();
  uartStart();
  btInit();
  embSysInfoBegin();
  netBegin();
  webBegin();
  if (embCoredumpVorhanden()) Serial.print("Absturzbericht vom letzten Lauf liegt vor: \"coredump\"\r\n");
  logPrintf("Start %s %s", FW_NAME, FW_VERSION);

  char kopf[256];
  snprintf(kopf, sizeof(kopf),
           "\x1b[1m" FW_NAME " " FW_VERSION "\x1b[0m  UART %lu %s (RX GPIO%d, TX GPIO%d)  %dx%d\r\n"
           "Wischen quer: Seiten, hoch/runter: Verlauf. Konsole \"help\", Web " GERAETE_NAME ".local\r\n"
           "BLE-Tastatur: Info-Seite, Knopf \"Tastatur koppeln\".\r\n\r\n",
           (unsigned long)g_einst.baud, g_einst.format, VT_UART_RX_PIN, VT_UART_TX_PIN, g_term.spalten(),
           g_term.zeilen());
  g_term.feed(kopf);

  konsoleInfo();
  konsoleHilfe();
}

void loop() {
  konsoleLoop();
  netLoop();
  // Waehrend eines OTA-Uploads nur das Noetigste: kein Bildaufbau, der den
  // Flash-Schreiber ausbremst.
  if (netOtaLaeuft()) return;
  webLoop();
  dnsReverseRefreshIfNeeded();
  // Hoechstens 4 KB je Runde, damit Konsole, Touch und Bildaufbau
  // auch bei Dauerempfang drankommen.
  uartPumpe(g_term, 4096);
  btLoop(g_term);
  // Wischen nach links = naechste Seite (Terminal -> Info -> Einstellungen
  // -> WLAN -> Stecker),
  // nach rechts = vorige; Antippen: vom Terminal zur Info-Seite, von jeder
  // anderen Seite zurueck zum Terminal -- ausser auf dem Knopf "Tastatur
  // koppeln" der Info-Seite; BOOT-Taste = naechste Seite.
  // Im Terminal: Wischen nach unten blaettert eine halbe Seite zurueck in den
  // Verlauf, nach oben wieder vor; Antippen im Verlauf springt ans Ende.
  const bool im_terminal = anzeigeSeite() == Seite::TERMINAL;
  switch (touchEreignis()) {
    case TouchEreignis::WISCH_RUNTER:
      if (im_terminal) g_term.blaettern(g_term.zeilen() / 2);
      break;
    case TouchEreignis::WISCH_HOCH:
      if (im_terminal) g_term.blaettern(-(g_term.zeilen() / 2));
      break;
    case TouchEreignis::WISCH_LINKS:
    case TouchEreignis::TASTE:
      anzeigeSeiteWeiter(+1);
      break;
    case TouchEreignis::WISCH_RECHTS:
      anzeigeSeiteWeiter(-1);
      break;
    case TouchEreignis::TIPPEN: {
      int16_t x, y;
      touchTippOrt(x, y);
      if (anzeigeKoppelnKnopf(x, y))
        btKoppeln();
      else if (anzeigeEinstTipp(x, y))
        ;  // Einstellungsseite: Tippen aendert Werte, bleibt auf der Seite
      else if (im_terminal && g_term.ansichtVersatz() > 0)
        g_term.ansichtEnde();
      else
        anzeigeSeite(anzeigeSeite() == Seite::TERMINAL ? Seite::INFO : Seite::TERMINAL);
      break;
    }
    default:
      break;
  }
  anzeigeZeichnen(g_term);
}

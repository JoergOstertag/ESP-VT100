#include "info.h"

#include <Arduino.h>

#include "board_info.h"
#include "config.h"
#include "einstellungen.h"
#include "netz.h"
#include "uart_term.h"

const char *infoUsbZustand() {
#if ARDUINO_USB_MODE && ARDUINO_USB_CDC_ON_BOOT
  if (!HWCDC::isPlugged()) return "getrennt (andere Stromquelle)";
  return HWCDC::isConnected() ? "am Rechner (Konsole offen)" : "angesteckt (nur Strom)";
#else
  return nullptr;  // USB-UART-Bruecke: nicht feststellbar, Zeile entfaellt
#endif
}

void infoZeilen(InfoAusgabe aus, void *ctx, bool kurz) {
  char z[160];
  snprintf(z, sizeof(z), "Firmware: %s, Ver: %s (%s %s)", FW_NAME, FW_VERSION, __DATE__, __TIME__);
  aus(z, ctx);
  snprintf(z, sizeof(z), "Board: %s", BOARD_NAME);
  aus(z, ctx);
  const vt::EmulationInfo &emu = vt::EMULATIONEN[(int)g_term.emulation()];
  snprintf(z, sizeof(z), "Emulation: %s (%u)%s, Gegenstelle TERM=%s", emu.titel, (unsigned)emu.jahr,
           g_term.vt52Modus() ? " im VT52-Modus" : "", emu.term);
  aus(z, ctx);
  snprintf(z, sizeof(z), "Terminal: %dx%d, UART %lu Baud %s, UTF-8 %s", g_term.spalten(), g_term.zeilen(),
           (unsigned long)g_einst.baud, g_einst.format, g_einst.utf8 ? "an" : "aus");
  aus(z, ctx);
  // WLAN, Zugangspunkt (mit Passwort: Display und Konsole hat nur, wer
  // das Geraet in der Hand hat) und Telnet
  netzInfo(aus, ctx, true);
  if (const char *usb = infoUsbZustand()) {
    snprintf(z, sizeof(z), "USB: %s", usb);
    aus(z, ctx);
  }
  const UartStatistik &u = uartStatistik();
  const vt::Statistik &s = g_term.statistik();
  // Zwei Zeilen, damit beide auf das Display passen (80 Zeichen)
  snprintf(z, sizeof(z), "UART: empfangen %lu, gesendet %lu Bytes%s", (unsigned long)u.rx, (unsigned long)u.tx,
           telnetVerbunden() ? " (Telnet ist Quelle)" : "");
  if (u.verworfen) {
    const size_t l = strlen(z);
    snprintf(z + l, sizeof(z) - l, ", verworfen %lu", (unsigned long)u.verworfen);
  }
  aus(z, ctx);
  snprintf(z, sizeof(z), "UART-Fehler: Ueberlauf %lu, Rahmen %lu, Paritaet %lu, Unterbrechung %lu",
           (unsigned long)u.ueberlauf, (unsigned long)u.rahmen, (unsigned long)u.paritaet,
           (unsigned long)u.unterbrechung);
  aus(z, ctx);
  snprintf(z, sizeof(z), "Sequenzen: %lu ausgewertet, %lu nicht unterstuetzt%s%s", (unsigned long)s.sequenzen,
           (unsigned long)s.unbekannt, s.unbekannt ? " (zuletzt " : "", s.unbekannt ? s.letzte_unbekannt : "");
  if (s.unbekannt) strncat(z, ")", sizeof(z) - strlen(z) - 1);
  aus(z, ctx);
  if (!kurz) {
    snprintf(z, sizeof(z), "Chip: %s Rev %d, %d Kerne, %lu MHz; Flash %lu KB; Abbild %lu KB, frei %lu KB",
             ESP.getChipModel(), ESP.getChipRevision(), ESP.getChipCores(),
             (unsigned long)ESP.getCpuFreqMHz(), (unsigned long)(ESP.getFlashChipSize() / 1024),
             (unsigned long)(ESP.getSketchSize() / 1024), (unsigned long)(ESP.getFreeSketchSpace() / 1024));
    aus(z, ctx);
    snprintf(z, sizeof(z), "Heap: frei %lu von %lu, minimal %lu, groesster Block %lu",
             (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getHeapSize(),
             (unsigned long)ESP.getMinFreeHeap(), (unsigned long)ESP.getMaxAllocHeap());
    aus(z, ctx);
    if (ESP.getPsramSize() > 0) {
      snprintf(z, sizeof(z), "PSRAM: frei %lu von %lu", (unsigned long)ESP.getFreePsram(),
               (unsigned long)ESP.getPsramSize());
      aus(z, ctx);
    }
  }
  aus("IO-Pins:", ctx);
  for (int i = 0; i < BOARD_PIN_ANZAHL; ++i) {
    snprintf(z, sizeof(z), "  %-18s -> Pin %d (GPIO%d)", BOARD_PINS[i].funktion, BOARD_PINS[i].gpio,
             BOARD_PINS[i].gpio);
    aus(z, ctx);
  }
}

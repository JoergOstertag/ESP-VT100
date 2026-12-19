#include "info.h"

#include <Arduino.h>
#include <emb_usb_status.h>

#include "board_info.h"
#include "bt_tastatur.h"
#include "config.h"
#include "einstellungen.h"
#include "net.h"
#include "telnet_client.h"
#include "uart_term.h"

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
  snprintf(z, sizeof(z), "Terminal: %dx%d, UART %lu Baud %s, UTF-8 %s, Verlauf %d/%d", g_term.spalten(),
           g_term.zeilen(), (unsigned long)g_einst.baud, g_einst.format, g_einst.utf8 ? "an" : "aus",
           g_term.verlaufZeilen(), g_term.verlaufGroesse());
  aus(z, ctx);
  snprintf(z, sizeof(z), "Optionen: Handshake %s%s, Echo %s, Enter %s, LF %s, Ruecktaste %s",
           g_einst.xonxoff ? "XON/XOFF" : "aus", uartAngehalten() ? " (angehalten)" : "", g_einst.echo ? "an" : "aus",
           g_einst.enter_crlf ? "CR+LF" : "CR", g_einst.lf_cr ? "wie CR+LF" : "nur LF", g_einst.bs_08 ? "BS" : "DEL");
  aus(z, ctx);
  if (netIstVerbunden())
    snprintf(z, sizeof(z), "WLAN: \"%s\", %d dBm, Kanal %d, IP %s", netSsid().c_str(), netRssi(), netKanal(),
             netIp().c_str());
  else if (netIstHotspot())
    snprintf(z, sizeof(z), "WLAN: eigener Hotspot \"%s\"%s, IP %s", netSsid().c_str(),
             netHotspotMitPasswort() ? " (mit Passwort)" : " (offen)", netIp().c_str());
  else
    snprintf(z, sizeof(z), "WLAN: nicht verbunden%s", netIstEingerichtet() ? " (Aufbau laeuft)" : ", nichts eingerichtet");
  aus(z, ctx);
  telnetZustand(z, sizeof(z));
  aus(z, ctx);
  snprintf(z, sizeof(z), "Name (mDNS): %s", netHostname().c_str());
  aus(z, ctx);
  snprintf(z, sizeof(z), "Name (DNS): %s", netDnsStatus().c_str());
  aus(z, ctx);
  if (!kurz) {
    snprintf(z, sizeof(z), "OTA: %s", netOtaMitPasswort() ? "mit Passwort, Port 3232" : "aus (kein Passwort beim Build)");
    aus(z, ctx);
  }
  btStatusZeile(z, sizeof(z));
  aus(z, ctx);
  if (embUsbBekannt()) {
    snprintf(z, sizeof(z), "USB: %s", embUsbZustandText());
    aus(z, ctx);
  }
  const UartStatistik &u = uartStatistik();
  const vt::Statistik &s = g_term.statistik();
  // Zwei Zeilen, damit beide auf das Display passen (80 Zeichen)
  snprintf(z, sizeof(z), "UART: empfangen %lu, gesendet %lu Bytes%s", (unsigned long)u.rx, (unsigned long)u.tx,
           telnetVerbunden() ? " (Telnet ist Quelle)" : "");
  if (u.verworfen) {  // Ausgabe, waehrend die Gegenstelle zu lange XOFF hielt
    const size_t l = strlen(z);
    snprintf(z + l, sizeof(z) - l, ", verworfen (XOFF) %lu", (unsigned long)u.verworfen);
  }
  if (u.telnet_verworfen) {  // Empfang, waehrend Telnet die Quelle war
    const size_t l = strlen(z);
    snprintf(z + l, sizeof(z) - l, ", verworfen (Telnet) %lu", (unsigned long)u.telnet_verworfen);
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

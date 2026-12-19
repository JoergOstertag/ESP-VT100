// Telnet-Client -- siehe telnet_client.h.
//
// Laufzeit: telnetLoop() blockiert nie laenger als ein Lesezugriff. Der
// TCP-Aufbau (DNS + connect, bis TELNET_TIMEOUT_MS) laeuft in einem eigenen
// kurzlebigen Task, damit Anzeige, Konsole und Web weiterlaufen.
#include "telnet_client.h"

#include <Arduino.h>
#include <WiFi.h>
#include <emb_log.h>

#include <atomic>

#include "config.h"
#include "einstellungen.h"
#include "info.h"
#include "net.h"
#include "telnet.h"

namespace {

enum Zustand : uint8_t { AUS, VERBINDE, VERBUNDEN };

telnet::Protokoll s_proto;
WiFiClient s_client;
Zustand s_zustand = AUS;
// Ergebnis des Verbindungs-Tasks. Bis s_task_fertig true ist, gehoert
// s_client dem Task; loop() fasst ihn solange nicht an.
std::atomic<bool> s_task_fertig{false};
std::atomic<bool> s_task_ok{false};
bool s_abbrechen = false;  // trennen waehrend des Aufbaus

char s_ziel_host[64];
uint16_t s_ziel_port = 0;
bool s_auto_pause = false;  // nach "trennen" nicht selbst wieder verbinden
uint32_t s_naechster_versuch = 0;
uint32_t s_warte_ms = TELNET_WIEDER_MIN_MS;
uint32_t s_pruef_zeit = 0;
uint32_t s_rx = 0, s_tx = 0;

// Zuletzt an den Server gemeldeter Terminaltyp und Groesse
int s_emu_gemeldet = -1, s_zeilen_gemeldet = -1;

// TERMINAL-TYPE nach RFC 1091 aus dem TERM-Namen der Emulation:
// "vt100 / xterm" -> "VT100", "dumb" -> "DUMB". Unix-telnetd macht daraus
// wieder TERM=vt100.
void terminaltyp(char *buf, size_t n) {
  const char *t = vt::EMULATIONEN[(int)g_term.emulation()].term;
  size_t i = 0;
  for (; t[i] && t[i] != ' ' && i < n - 1; ++i) buf[i] = (char)toupper((unsigned char)t[i]);
  buf[i] = 0;
}

// Meldung in Klammern ins Terminal (reiner Text, versteht jede Emulation),
// auf die Konsole und ins Ringlog
void melden(const char *text) {
  char z[140];  // Meldungen bis 128 Zeichen + Klammern + CR LF
  snprintf(z, sizeof(z), "\r\n[%s]\r\n", text);
  g_term.feed(z);
  Serial.printf("[telnet] %s\r\n", text);
  logPrintf("[telnet] %s", text);
}

void anServer(const uint8_t *p, size_t n, void *) {
  s_client.write(p, n);
  s_tx += n;
}

void anTerminal(const uint8_t *p, size_t n, void *ctx) {
  static_cast<vt::Terminal *>(ctx)->feed(p, n);
  s_rx += n;
}

void verbindeTask(void *) {
  const bool ok = s_client.connect(s_ziel_host, s_ziel_port, TELNET_TIMEOUT_MS) != 0;
  s_task_ok.store(ok);
  s_task_fertig.store(true);  // zuletzt: danach gehoert s_client wieder loop()
  vTaskDelete(nullptr);
}

// Kann ueberhaupt ein Server erreichbar sein? (Im eigenen Hotspot: ein
// Rechner, der sich dort angemeldet hat.)
bool netzBereit() { return netIstVerbunden() || netIstHotspot(); }

void verbindungStarten() {
  if (s_zustand != AUS) return;
  if (!einstellungenHostGueltig(g_einst.telnet_host)) {
    melden("Telnet: kein Ziel eingetragen (\"telnet <host> [port]\" oder Web)");
    return;
  }
  einstellungenText(s_ziel_host, sizeof(s_ziel_host), g_einst.telnet_host);
  s_ziel_port = g_einst.telnet_port;
  s_abbrechen = false;
  s_task_fertig.store(false);
  s_zustand = VERBINDE;
  char z[100];
  snprintf(z, sizeof(z), "Telnet: verbinde mit %s:%u ...", s_ziel_host, s_ziel_port);
  melden(z);
  if (xTaskCreate(verbindeTask, "telnet", 4096, nullptr, 1, nullptr) != pdPASS) {
    s_zustand = AUS;
    melden("Telnet: kein Speicher fuer den Verbindungsaufbau");
  }
}

void wiederPlanen() {
  s_naechster_versuch = millis() + s_warte_ms;
  s_warte_ms = s_warte_ms * 2 > TELNET_WIEDER_MAX_MS ? TELNET_WIEDER_MAX_MS : s_warte_ms * 2;
}

}  // namespace

void telnetStart() {
  s_proto.sendeRueckruf(anServer, nullptr);
  s_proto.datenRueckruf(anTerminal, &g_term);
}

void telnetLoop(vt::Terminal &t, size_t max) {
  const uint32_t jetzt = millis();
  char z[128];  // Host bis 63 + Port + Typ bis 15 Zeichen + Text

  if (s_zustand == VERBINDE) {
    if (!s_task_fertig.load()) return;
    if (s_abbrechen) {
      s_client.stop();
      s_zustand = AUS;
      melden("Telnet: Aufbau abgebrochen");
      return;
    }
    if (!s_task_ok.load()) {
      s_client.stop();
      s_zustand = AUS;
      snprintf(z, sizeof(z), "Telnet: %s:%u nicht erreichbar", s_ziel_host, s_ziel_port);
      melden(z);
      wiederPlanen();
      return;
    }
    s_client.setNoDelay(true);  // Tastendruecke sofort, nicht gesammelt
    char typ[16];
    terminaltyp(typ, sizeof(typ));
    s_proto.start(typ, t.spalten(), t.zeilen());
    s_emu_gemeldet = (int)t.emulation();
    s_zeilen_gemeldet = t.zeilen();
    s_rx = s_tx = 0;
    s_warte_ms = TELNET_WIEDER_MIN_MS;
    s_zustand = VERBUNDEN;
    snprintf(z, sizeof(z), "Telnet: verbunden mit %s:%u (TERM %s)", s_ziel_host, s_ziel_port, typ);
    melden(z);
    return;
  }

  if (s_zustand == VERBUNDEN) {
    // Emulation oder Zeilenzahl umgestellt: dem Server melden (NAWS sofort,
    // der Typ gilt beim naechsten "TERMINAL-TYPE SEND")
    if ((int)t.emulation() != s_emu_gemeldet || t.zeilen() != s_zeilen_gemeldet) {
      char typ[16];
      terminaltyp(typ, sizeof(typ));
      s_proto.terminal(typ, t.spalten(), t.zeilen());
      s_emu_gemeldet = (int)t.emulation();
      s_zeilen_gemeldet = t.zeilen();
    }
    uint8_t buf[256];
    size_t gesamt = 0;
    while (gesamt < max) {
      const int verf = s_client.available();
      if (verf <= 0) break;
      size_t n = (size_t)verf;
      if (n > sizeof(buf)) n = sizeof(buf);
      if (n > max - gesamt) n = max - gesamt;
      const int gelesen = s_client.read(buf, n);
      if (gelesen <= 0) break;
      s_proto.empfange(buf, (size_t)gelesen);
      gesamt += (size_t)gelesen;
    }
    // Abbruch erkennen: connected() fragt den Socket ab, deshalb nur alle
    // 200 ms und nur, wenn gerade nichts zu lesen war
    if (gesamt == 0 && jetzt - s_pruef_zeit >= 200) {
      s_pruef_zeit = jetzt;
      if (!s_client.connected()) {
        s_client.stop();
        s_zustand = AUS;
        melden("Telnet: Verbindung vom Server beendet");
        wiederPlanen();
      }
    }
    return;
  }

  // AUS: automatisch (wieder) verbinden
  if (g_einst.telnet_auto && !s_auto_pause && g_einst.telnet_host[0] && netzBereit() &&
      (int32_t)(jetzt - s_naechster_versuch) >= 0)
    verbindungStarten();
}

void telnetVerbinden() {
  s_auto_pause = false;
  s_warte_ms = TELNET_WIEDER_MIN_MS;
  if (s_zustand == VERBUNDEN) {
    // Anderes Ziel: alte Verbindung erst sauber beenden
    s_client.stop();
    s_zustand = AUS;
  }
  if (s_zustand == VERBINDE) return;  // laeuft schon
  verbindungStarten();
}

void telnetTrennen() {
  s_auto_pause = true;
  if (s_zustand == VERBINDE) {
    s_abbrechen = true;  // der Task endet von selbst (Timeout)
  } else if (s_zustand == VERBUNDEN) {
    s_client.stop();
    s_zustand = AUS;
    melden("Telnet: getrennt");
  } else {
    Serial.print("[telnet] nicht verbunden (automatisches Verbinden pausiert)\r\n");
  }
}

bool telnetVerbunden() { return s_zustand == VERBUNDEN; }

void telnetSenden(const uint8_t *p, size_t n) {
  if (s_zustand == VERBUNDEN) s_proto.sende(p, n);
}

bool telnetLokalesEcho() { return s_zustand == VERBUNDEN && !s_proto.serverEcho(); }

void telnetZustand(char *z, size_t n) {
  switch (s_zustand) {
    case VERBUNDEN:
      snprintf(z, n, "Telnet: verbunden mit %s:%u, empfangen %lu, gesendet %lu Bytes", s_ziel_host, s_ziel_port,
               (unsigned long)s_rx, (unsigned long)s_tx);
      break;
    case VERBINDE:
      snprintf(z, n, "Telnet: verbinde mit %s:%u ...", s_ziel_host, s_ziel_port);
      break;
    default:
      if (g_einst.telnet_host[0])
        snprintf(z, n, "Telnet: aus, Ziel %s:%u%s", g_einst.telnet_host, g_einst.telnet_port,
                 g_einst.telnet_auto ? (s_auto_pause ? " (automatisch, pausiert)" : " (automatisch)") : "");
      else
        snprintf(z, n, "Telnet: aus, kein Ziel eingetragen");
      break;
  }
}

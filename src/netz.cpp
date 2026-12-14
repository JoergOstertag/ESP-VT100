// Netz: WLAN, Konfigurationsseite (Port 80) und Telnet-Client -- siehe
// netz.h. Das Telnet-Protokoll selbst (IAC, Optionsverhandlung) steht in
// telnet.cpp und ist auf dem Rechner getestet; hier nur die Anbindung an
// WiFiClient, WebServer und das Terminal.
//
// Laufzeit: netzLoop() blockiert nie laenger als einen Lesezugriff. Der
// TCP-Verbindungsaufbau (DNS + connect, bis TELNET_TIMEOUT_MS) laeuft in
// einem eigenen kurzlebigen Task, damit Anzeige und Konsole weiterlaufen.
#include "netz.h"

#include <Arduino.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>

#include <atomic>

#include "config.h"
#include "einstellungen.h"
#include "info.h"
#include "telnet.h"
#include "uart_term.h"

namespace {

// ------------------------------------------------------------------ WLAN

WebServer s_web(NETZ_WEB_PORT);
bool s_web_laeuft = false;
bool s_ap_an = false;
bool s_sta_verbunden = false;  // letzter bekannter Zustand (fuer Meldungen)
uint32_t s_sta_start = 0;      // Beginn des Verbindungsversuchs
uint32_t s_wlan_pruefung = 0;  // letzte Zustandspruefung
uint32_t s_wlan_neu_bei = 0;   // != 0: WLAN zu diesem Zeitpunkt neu aufbauen
char s_ap_ssid[24];

// Zufallspasswort fuer den Zugangspunkt: 10 Zeichen ohne Verwechsler
// (kein 0/O, 1/l/I). esp_random() ist echter Zufall, sobald das Funkteil
// laeuft -- deshalb erst nach WiFi.mode() aufrufen.
void apPasswortErzeugen() {
  static const char ZEICHEN[] = "abcdefghjkmnpqrstuvwxyz23456789";
  for (int i = 0; i < 10; ++i) g_einst.ap_pw[i] = ZEICHEN[esp_random() % (sizeof(ZEICHEN) - 1)];
  g_einst.ap_pw[10] = 0;
  einstellungenSpeichern();
}

void apStarten() {
  if (s_ap_an) return;
  WiFi.mode(g_einst.wlan_ssid[0] ? WIFI_AP_STA : WIFI_AP);
  if (g_einst.ap_pw[0] == 0) apPasswortErzeugen();
  WiFi.softAP(s_ap_ssid, g_einst.ap_pw);
  s_ap_an = true;
  Serial.printf("[netz] Zugangspunkt %s, IP %s (Passwort: \"info\")\r\n", s_ap_ssid,
                WiFi.softAPIP().toString().c_str());
}

void wlanAufbauen() {
  s_ap_an = false;
  s_sta_verbunden = false;
  WiFi.persistent(false);  // Zugangsdaten nur in unserem NVS-Namensraum
  WiFi.disconnect(true);
  WiFi.softAPdisconnect(true);
  WiFi.setHostname(NETZ_HOSTNAME);  // vor mode(): DHCP-Name
  if (g_einst.wlan_ssid[0] == 0) {
    Serial.print("[netz] kein WLAN eingetragen -- eigener Zugangspunkt\r\n");
    apStarten();
    return;
  }
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(g_einst.wlan_ssid, g_einst.wlan_pw[0] ? g_einst.wlan_pw : nullptr);
  s_sta_start = millis();
  Serial.printf("[netz] verbinde mit WLAN \"%s\" ...\r\n", g_einst.wlan_ssid);
}

// Alle 500 ms: Zustandswechsel melden, Zugangspunkt als Rueckfallebene
void wlanPruefen() {
  const uint32_t jetzt = millis();
  if (s_wlan_neu_bei != 0 && (int32_t)(jetzt - s_wlan_neu_bei) >= 0) {
    s_wlan_neu_bei = 0;
    wlanAufbauen();
  }
  if (jetzt - s_wlan_pruefung < 500) return;
  s_wlan_pruefung = jetzt;
  if (g_einst.wlan_ssid[0] == 0) return;
  const bool verbunden = WiFi.status() == WL_CONNECTED;
  if (verbunden != s_sta_verbunden) {
    s_sta_verbunden = verbunden;
    if (verbunden)
      Serial.printf("[netz] WLAN verbunden, IP %s, http://%s.local/\r\n", WiFi.localIP().toString().c_str(),
                    NETZ_HOSTNAME);
    else
      Serial.print("[netz] WLAN getrennt -- versuche es weiter\r\n");
  }
  if (!verbunden && !s_ap_an && jetzt - s_sta_start > NETZ_STA_WARTEN_MS) {
    Serial.printf("[netz] WLAN \"%s\" nach %lu s nicht erreicht\r\n", g_einst.wlan_ssid,
                  NETZ_STA_WARTEN_MS / 1000);
    apStarten();
  }
}

// Kann ueberhaupt ein Telnet-Server erreichbar sein?
bool netzBereit() { return s_sta_verbunden || (s_ap_an && WiFi.softAPgetStationNum() > 0); }

// ---------------------------------------------------------------- Telnet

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
uint32_t s_tn_rx = 0, s_tn_tx = 0;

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

void melden(const char *text) {
  // Klammer-Meldung im Terminal (reiner Text, versteht jede Emulation) und
  // auf der Konsole
  char z[140];  // Meldungen bis 128 Zeichen + Klammern + CR LF
  snprintf(z, sizeof(z), "\r\n[%s]\r\n", text);
  g_term.feed(z);
  Serial.printf("[telnet] %s\r\n", text);
}

void anServer(const uint8_t *p, size_t n, void *) {
  s_client.write(p, n);
  s_tn_tx += n;
}

void anTerminal(const uint8_t *p, size_t n, void *ctx) {
  static_cast<vt::Terminal *>(ctx)->feed(p, n);
  s_tn_rx += n;
}

void verbindeTask(void *) {
  const bool ok = s_client.connect(s_ziel_host, s_ziel_port, TELNET_TIMEOUT_MS) != 0;
  s_task_ok.store(ok);
  s_task_fertig.store(true);  // zuletzt: danach gehoert s_client wieder loop()
  vTaskDelete(nullptr);
}

void verbindungStarten() {
  if (s_zustand != AUS) return;
  if (!einstellungenHostGueltig(g_einst.telnet_host)) {
    melden("Telnet: kein Ziel eingetragen (\"telnet <host> [port]\")");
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

void telnetPruefen(vt::Terminal &t, size_t max) {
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
    s_tn_rx = s_tn_tx = 0;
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

// ------------------------------------------------------- Konfigurationsseite

void htmlText(String &s, const char *t) {
  for (; *t; ++t) {
    switch (*t) {
      case '&': s += "&amp;"; break;
      case '<': s += "&lt;"; break;
      case '>': s += "&gt;"; break;
      case '"': s += "&quot;"; break;
      default: s += *t;
    }
  }
}

void infoInHtml(const char *zeile, void *ctx) {
  String &s = *static_cast<String *>(ctx);
  htmlText(s, zeile);
  s += '\n';
}

// Meldung nach einer Aktion, per Redirect "/?m=<nr>" (kein erneutes
// Absenden beim Neuladen)
const char *const MELDUNGEN[] = {
    "",
    "Gespeichert.",
    "Gespeichert, Verbindung wird aufgebaut.",
    "Verbindung getrennt.",
    "Ungueltiger Server: Buchstaben, Ziffern, . - : _ (hoechstens 63 Zeichen).",
    "Ungueltiger Port (1..65535).",
    "WLAN gespeichert, wird neu verbunden. Die Seite ist danach unter der neuen Adresse erreichbar.",
    "SSID zu lang (hoechstens 32 Zeichen).",
    "WLAN-Passwort: 8..63 Zeichen oder 64 Hex-Ziffern.",
};

void umleiten(int meldung) {
  s_web.sendHeader("Location", String("/?m=") + meldung);
  s_web.send(303, "text/plain", "");
}

void seiteZeigen() {
  String s;
  s.reserve(4096);
  s += F("<!DOCTYPE html><html lang=de><head><meta charset=utf-8>"
         "<meta name=viewport content='width=device-width,initial-scale=1'><title>ESP-VT100</title><style>"
         "body{font-family:sans-serif;max-width:42em;margin:1em auto;padding:0 1em}"
         "fieldset{margin:1em 0}label{display:block;margin:.5em 0}"
         "input[type=text],input[type=number],input[type=password]{width:100%;box-sizing:border-box}"
         "pre{background:#eee;padding:.5em;white-space:pre-wrap}.m{background:#ffd;padding:.5em}"
         "</style></head><body><h1>" FW_NAME " " FW_VERSION "</h1>");
  const int m = s_web.arg("m").toInt();
  if (m > 0 && m < (int)(sizeof(MELDUNGEN) / sizeof(MELDUNGEN[0]))) {
    s += F("<p class=m>");
    s += MELDUNGEN[m];
    s += F("</p>");
  }
  s += F("<pre>");
  netzInfo(infoInHtml, &s, false);  // ohne Passwort des Zugangspunkts
  s += F("</pre>");

  s += F("<form method=post action=/telnet><fieldset><legend>Telnet</legend>"
         "<label>Server (IP-Adresse oder Name)<input type=text name=host maxlength=63 value=\"");
  htmlText(s, g_einst.telnet_host);
  s += F("\"></label><label>Port<input type=number name=port min=1 max=65535 value=");
  s += g_einst.telnet_port;
  s += F("></label><label><input type=checkbox name=auto value=1");
  if (g_einst.telnet_auto) s += F(" checked");
  s += F("> beim Start und nach Abbruch automatisch verbinden</label>"
         "<button name=aktion value=verbinden>Speichern und verbinden</button> "
         "<button name=aktion value=speichern>Nur speichern</button> "
         "<button name=aktion value=trennen>Trennen</button></fieldset></form>");

  s += F("<form method=post action=/wlan><fieldset><legend>WLAN</legend>"
         "<label>SSID (leer = nur eigener Zugangspunkt)<input type=text name=ssid maxlength=32 value=\"");
  htmlText(s, g_einst.wlan_ssid);
  s += F("\"></label><label>Passwort (leer lassen = unveraendert)"
         "<input type=password name=pw maxlength=64 autocomplete=new-password></label>"
         "<label><input type=checkbox name=offen value=1> offenes Netz (Passwort loeschen)</label>"
         "<button>Speichern und neu verbinden</button></fieldset></form>"
         "<p>Dieselben Einstellungen gibt es auf der USB-Konsole (\"help\").</p></body></html>");
  s_web.send(200, "text/html; charset=utf-8", s);
}

void telnetFormular() {
  const String aktion = s_web.arg("aktion");
  if (aktion == "trennen") {
    telnetTrennen();
    umleiten(3);
    return;
  }
  String host = s_web.arg("host");
  host.trim();
  if (!einstellungenHostGueltig(host.c_str())) {
    umleiten(4);
    return;
  }
  const long port = s_web.arg("port").toInt();
  if (port < 1 || port > 65535) {
    umleiten(5);
    return;
  }
  einstellungenText(g_einst.telnet_host, sizeof(g_einst.telnet_host), host.c_str());
  g_einst.telnet_port = (uint16_t)port;
  g_einst.telnet_auto = s_web.hasArg("auto");
  einstellungenSpeichern();
  if (aktion == "verbinden") {
    telnetVerbinden();
    umleiten(2);
  } else {
    umleiten(1);
  }
}

bool wlanPasswortGueltig(const String &pw) {
  if (pw.length() >= 8 && pw.length() <= 63) return true;
  if (pw.length() != 64) return false;
  for (size_t i = 0; i < 64; ++i)
    if (!isxdigit((unsigned char)pw[i])) return false;
  return true;
}

void wlanFormular() {
  const String ssid = s_web.arg("ssid");
  const String pw = s_web.arg("pw");
  if (ssid.length() > 32) {
    umleiten(7);
    return;
  }
  if (pw.length() > 0 && !wlanPasswortGueltig(pw)) {
    umleiten(8);
    return;
  }
  einstellungenText(g_einst.wlan_ssid, sizeof(g_einst.wlan_ssid), ssid.c_str());
  if (s_web.hasArg("offen"))
    g_einst.wlan_pw[0] = 0;
  else if (pw.length() > 0)
    einstellungenText(g_einst.wlan_pw, sizeof(g_einst.wlan_pw), pw.c_str());
  einstellungenSpeichern();
  umleiten(6);
  // Erst nach der Antwort umschalten, sonst bricht die Seite ab
  s_wlan_neu_bei = millis() + 1000;
}

void webStarten() {
  if (s_web_laeuft) return;
  s_web.on("/", HTTP_GET, seiteZeigen);
  s_web.on("/telnet", HTTP_POST, telnetFormular);
  s_web.on("/wlan", HTTP_POST, wlanFormular);
  s_web.onNotFound([] { s_web.send(404, "text/plain", "nicht gefunden"); });
  s_web.begin();
  s_web_laeuft = true;
}

}  // namespace

// ------------------------------------------------------------ Schnittstelle

void netzStart() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(s_ap_ssid, sizeof(s_ap_ssid), NETZ_AP_PRAEFIX "%02X%02X", mac[4], mac[5]);
  s_proto.sendeRueckruf(anServer, nullptr);
  s_proto.datenRueckruf(anTerminal, &g_term);
  wlanAufbauen();
  webStarten();
  if (MDNS.begin(NETZ_HOSTNAME)) MDNS.addService("http", "tcp", NETZ_WEB_PORT);
}

void netzLoop(vt::Terminal &t, size_t max) {
  wlanPruefen();
  s_web.handleClient();
  telnetPruefen(t, max);
}

void netzWlanNeu() { wlanAufbauen(); }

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

void terminalSenden(const uint8_t *p, size_t n, bool tastatur) {
  if (s_zustand != VERBUNDEN) {
    uartSenden(p, n);
    return;
  }
  // NVT: echot der Server nicht selbst (kein "WILL ECHO"), zeigt das
  // Terminal die getippten Zeichen an -- nur Tastatur, nie die Antworten
  // des Terminals (DA, Cursorposition).
  if (tastatur && !s_proto.serverEcho()) g_term.feed(p, n);
  s_proto.sende(p, n);
}

void netzInfo(NetzAusgabe aus, void *ctx, bool ap_passwort) {
  char z[128];
  if (g_einst.wlan_ssid[0] == 0) {
    aus("WLAN: kein Netz eingetragen (\"wlan-ssid\" oder Konfigurationsseite)", ctx);
  } else if (WiFi.status() == WL_CONNECTED) {
    snprintf(z, sizeof(z), "WLAN: \"%s\" IP %s, %d dBm, http://%s.local/", g_einst.wlan_ssid,
             WiFi.localIP().toString().c_str(), (int)WiFi.RSSI(), NETZ_HOSTNAME);
    aus(z, ctx);
  } else {
    snprintf(z, sizeof(z), "WLAN: \"%s\" nicht verbunden", g_einst.wlan_ssid);
    aus(z, ctx);
  }
  if (s_ap_an) {
    // Das Passwort nur auf Display und USB-Konsole (wer das Geraet in der
    // Hand hat), nie auf der Webseite
    snprintf(z, sizeof(z), "Zugangspunkt: %s, Passwort %s, IP %s", s_ap_ssid,
             ap_passwort ? g_einst.ap_pw : "(siehe Display)", WiFi.softAPIP().toString().c_str());
    aus(z, ctx);
  }
  switch (s_zustand) {
    case VERBUNDEN:
      snprintf(z, sizeof(z), "Telnet: verbunden mit %s:%u, empfangen %lu, gesendet %lu Bytes", s_ziel_host,
               s_ziel_port, (unsigned long)s_tn_rx, (unsigned long)s_tn_tx);
      break;
    case VERBINDE:
      snprintf(z, sizeof(z), "Telnet: verbinde mit %s:%u ...", s_ziel_host, s_ziel_port);
      break;
    default:
      if (g_einst.telnet_host[0])
        snprintf(z, sizeof(z), "Telnet: aus, Ziel %s:%u%s", g_einst.telnet_host, g_einst.telnet_port,
                 g_einst.telnet_auto ? (s_auto_pause ? " (automatisch, pausiert)" : " (automatisch)") : "");
      else
        snprintf(z, sizeof(z), "Telnet: aus, kein Ziel eingetragen");
      break;
  }
  aus(z, ctx);
}

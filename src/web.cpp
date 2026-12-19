#include "web.h"

#include <WebServer.h>
#include <WiFi.h>

#include <emb_api.h>
#include <emb_api_web.h>
#include <emb_diag.h>
#include <emb_dnsrev.h>
#include <emb_global_rev.h>
#include <emb_html.h>
#include <emb_log.h>
#include <emb_log_web.h>
#include <emb_portal.h>
#include <emb_sysinfo.h>
#include <emb_text.h>
#include <emb_usb_status.h>
#include <emb_web_auth.h>
#include <emb_webupdate.h>
#include <emb_wifi.h>
#include <emb_wifi_known.h>
#include <emb_wifi_known_page.h>
#include <emb_wifi_page.h>

#include "board_info.h"
#include "bt_tastatur.h"
#include "config.h"
#include "einstellungen.h"
#include "info.h"
#include "net.h"
#include "telnet_client.h"
#include "uart_term.h"
#include "vt100.h"

extern vt::Terminal g_term;

namespace {

WebServer server(80);
uint32_t s_neustart_um = 0;  // 0 = kein Neustart vorgemerkt

const char *WEB_PASS_HINWEIS = "~/bin/claude/config/esp-flash/web-password";

String esc(const String &roh) { return embHtmlEscape(roh); }

void neustartVormerken() {
  s_neustart_um = millis() + 1500;  // erst die Antwort ausliefern
  if (s_neustart_um == 0) s_neustart_um = 1;
}

const char CSS[] =
    "<style>"
    "body{font-family:system-ui,sans-serif;margin:0;padding:1rem;background:#f6f6f4;color:#1a1a1a}"
    "h1{font-size:1.3rem}h2{font-size:1.05rem;margin-top:1.5rem}"
    "table{border-collapse:collapse;width:100%;max-width:52rem}"
    "td,th{padding:.35rem .5rem;border-bottom:1px solid #ddd;text-align:left;vertical-align:top}"
    "a{color:#0b5}nav a{margin-right:1rem}"
    ".card{border:1px solid #ccc;border-radius:.4rem;padding:.2rem .8rem;margin:.8rem 0}"
    "label{display:block;margin:.5rem 0}"
    "input,select{font-size:1rem;padding:.35rem;max-width:100%}"
    "input[type=submit],button{padding:.55rem .9rem;margin:.3rem 0}"
    "pre.term{background:#000;color:#ddd;padding:.5rem;overflow-x:auto;font-size:.8rem;line-height:1.1}"
    "@media(prefers-color-scheme:dark){body{background:#16181a;color:#e8e8e8}td,th,.card{border-color:#333}}"
    "</style>";

String kopf(const String &titel) {
  String h = F("<!doctype html><html lang=\"de\"><head><meta charset=\"utf-8\">"
               "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>");
  h += esc(titel);
  h += F("</title>");
  h += CSS;
  // Jede Unterseite verlinkt oben auf die Hauptseite (globale Regel)
  h += F("</head><body><nav><a href=\"/\">&larr; Hauptseite</a><a href=\"/info\">Info</a>"
         "<a href=\"/bildschirm\">Bildschirm</a><a href=\"/wifi\">WLAN</a>"
         "<a href=\"/update\">Firmware</a><a href=\"/ringlog\">Meldungen</a></nav><h1>");
  h += esc(titel);
  h += F("</h1><p><small>" FW_NAME " Ver: " FW_VERSION " (" __DATE__ ")</small></p>");
  return h;
}

String fuss() { return F("</body></html>"); }

// Zugangsregel fuer alle Seiten (emb_web_zugang.h): im verbundenen WLAN
// offen, im Hotspot offen solange nichts eingerichtet ist, sonst admin +
// Web-Passwort.
bool zugang() {
  return embWebZugangOk(server, netIstEingerichtet(), netWebPasswort(), "admin", GERAETE_NAME,
                        WEB_PASS_HINWEIS);
}

void sendeErgebnis(const char *ueberschrift, const String &text, bool fehler, int code = 200) {
  EmbWifiResultInfo r;
  r.titel = "WLAN - " GERAETE_NAME;
  r.css = CSS;
  r.ueberschrift = ueberschrift;
  r.text = text.c_str();
  r.fehler = fehler;
  server.send(code, "text/html; charset=utf-8", embWifiResultPageHtml<String>(r));
}

// Schreibende Formulare zusaetzlich mit CSRF-Token
bool schreibenErlaubt() {
  if (!zugang()) return false;
  if (!embCsrfOk(server)) {
    sendeErgebnis("Abgelehnt",
                  "Ungueltiges oder fehlendes Formular-Token - die Seite neu laden und noch einmal absenden.",
                  true, 403);
    return false;
  }
  return true;
}

// Text des Terminals, eine Zeile je Bildschirmzeile. Der Puffer haelt CP437;
// fuer die Webseite werden Zeichen >= 0x80 als '?' gezeigt, Rahmen bleiben
// lesbar genug.
String bildschirmText() {
  String t;
  char z[vt::MAX_SPALTEN + 2];
  for (int i = 0; i < g_term.zeilen(); ++i) {
    g_term.zeileText(i, z, sizeof(z));
    for (char *p = z; *p; ++p)
      if ((uint8_t)*p >= 0x80 || (uint8_t)*p < 0x20) *p = '?';
    t += z;
    t += '\n';
  }
  return t;
}

void infoZeileHtml(const char *zeile, void *ctx) {
  String *s = static_cast<String *>(ctx);
  *s += "<tr><td colspan=\"2\">" + esc(String(zeile)) + "</td></tr>";
}

// ---- Seiten ---------------------------------------------------------------

void handleRoot() {
  if (!zugang()) return;
  dnsReverseRefreshIfNeeded();
  String s = kopf("ESP-Terminal");
  s += F("<p>Terminal (VT100 und aeltere Emulationen): zeigt, was am UART-Stecker oder von einem "
         "Telnet-Server ankommt, und schickt Tastatureingaben (BLE-Tastatur, USB-Konsole oder diese "
         "Seite) zurueck.</p><h2>Geraet</h2><table>");
  s += "<tr><td>Netz</td><td>" + esc(netSsid()) + (netIstHotspot() ? " (eigener Hotspot)" : "") + "</td></tr>";
  s += "<tr><td>IP</td><td>" + netIp() + "</td></tr>";
  s += "<tr><td>Name (mDNS)</td><td>" + netHostname() + "</td></tr>";
  s += "<tr><td>Name (DNS)</td><td>" + esc(netDnsStatus()) + "</td></tr>";
  char b[160];
  snprintf(b, sizeof(b), "%s, %dx%d, UART %lu Baud %s", vt::EMULATIONEN[(int)g_term.emulation()].titel,
           g_term.spalten(), g_term.zeilen(), (unsigned long)g_einst.baud, g_einst.format);
  s += "<tr><td>Terminal</td><td>" + String(b) + "</td></tr>";
  btStatusZeile(b, sizeof(b));
  s += "<tr><td>Tastatur</td><td>" + esc(String(b)) + "</td></tr></table>";
  // Telnet: Ziel (IP-Adresse oder Name) und Port, automatisch verbinden
  telnetZustand(b, sizeof(b));
  s += "<h2>Telnet</h2><p>" + esc(String(b)) + "</p><form method=\"post\" action=\"/telnet\">" + embCsrfFeld() +
       "<label>Server (IP-Adresse oder Name) <input name=\"host\" maxlength=\"63\" value=\"" +
       esc(String(g_einst.telnet_host)) + "\"></label><label>Port <input name=\"port\" type=\"number\" min=\"1\" "
       "max=\"65535\" value=\"" + String(g_einst.telnet_port) + "\"></label>"
       "<label><input type=\"checkbox\" name=\"auto\" value=\"1\"" + (g_einst.telnet_auto ? " checked" : "") +
       "> beim Start und nach Abbruch automatisch verbinden</label>"
       "<button name=\"aktion\" value=\"verbinden\">Speichern und verbinden</button> "
       "<button name=\"aktion\" value=\"speichern\">Nur speichern</button> "
       "<button name=\"aktion\" value=\"trennen\">Trennen</button></form>"
       "<p><small>Solange die Verbindung steht, ist der Telnet-Server die Quelle: Eingaben gehen dorthin, "
       "der UART wird verworfen. Telnet ist unverschluesselt.</small></p>";
  s += "<h2>Senden</h2><form method=\"post\" action=\"/senden\">" + embCsrfFeld() +
       "<label>Text (mit Enter = CR am Ende) <input name=\"text\" size=\"40\"></label>"
       "<input type=\"submit\" value=\"An die Gegenstelle senden\"></form>";
  s += F("<p><a href=\"/bildschirm\">Bildschirminhalt</a> &middot; <a href=\"/info\">Info und Pinbelegung</a>"
         " &middot; <a href=\"/wifi\">WLAN einrichten</a> &middot; <a href=\"/api/v1/state\">JSON-API</a></p>");
  s += fuss();
  server.send(200, "text/html; charset=utf-8", s);
}

void handleBildschirm() {
  if (!zugang()) return;
  String s = kopf("Bildschirm");
  s += "<pre class=\"term\">" + esc(bildschirmText()) + "</pre>";
  s += F("<p>Als Text: <a href=\"/bildschirm.txt\"><code>/bildschirm.txt</code></a>. Neu laden zeigt den "
         "aktuellen Stand.</p>");
  s += fuss();
  server.send(200, "text/html; charset=utf-8", s);
}

void handleBildschirmText() {
  if (!zugang()) return;
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain; charset=utf-8", bildschirmText());
}

void handleSenden() {
  if (!schreibenErlaubt()) return;
  const String t = server.arg("text");
  uartEingabe(reinterpret_cast<const uint8_t *>(t.c_str()), t.length());
  uartEingabe(reinterpret_cast<const uint8_t *>(g_einst.enter_crlf ? "\r\n" : "\r"), g_einst.enter_crlf ? 2 : 1);
  logPrintf("[web] %u Zeichen + CR gesendet", (unsigned)t.length());
  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "gesendet");
}

// POST /telnet: aktion = verbinden | speichern | trennen
void handleTelnet() {
  if (!schreibenErlaubt()) return;
  const String aktion = server.arg("aktion");
  if (aktion == "trennen") {
    telnetTrennen();
    server.sendHeader("Location", "/");
    server.send(303, "text/plain", "getrennt");
    return;
  }
  String host = server.arg("host");
  host.trim();
  const long port = server.arg("port").toInt();
  if (!einstellungenHostGueltig(host.c_str())) {
    sendeErgebnis("Telnet", "Ungueltiger Server: Buchstaben, Ziffern, . - : _ (hoechstens 63 Zeichen).", true, 400);
    return;
  }
  if (port < 1 || port > 65535) {
    sendeErgebnis("Telnet", "Ungueltiger Port (1..65535).", true, 400);
    return;
  }
  einstellungenText(g_einst.telnet_host, sizeof(g_einst.telnet_host), host.c_str());
  g_einst.telnet_port = (uint16_t)port;
  g_einst.telnet_auto = server.hasArg("auto");
  einstellungenSpeichern();
  logPrintf("[web] Telnet-Ziel %s:%ld%s", g_einst.telnet_host, port, g_einst.telnet_auto ? " (automatisch)" : "");
  if (aktion == "verbinden") telnetVerbinden();
  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "gespeichert");
}

void handleInfo() {
  if (!zugang()) return;
  dnsReverseRefreshIfNeeded();
  String s = kopf("Info und Pinbelegung");
  s += F("<p>VT100/ANSI-Terminal auf dem JC3248W535C (3,5\" Touch, ESP32-S3). Eingang ist der "
         "UART-Stecker P1; Eingabe ueber eine Bluetooth-LE-Tastatur, die USB-Konsole (115200 Baud, "
         "<code>help</code>) oder diese Weboberflaeche. Wischen am Display wechselt zwischen Terminal, "
         "Info, WLAN-QR-Code und Steckerbild.</p><h2>Geraet</h2><table>");
  s += "<tr><td>Neustart</td><td>" + esc(String(resetReasonText())) + "</td></tr>";
  s += "<tr><td>Bibliothek</td><td>global " + esc(String(embGlobalRev())) + "</td></tr>";
  if (embUsbBekannt()) s += "<tr><td>USB</td><td>" + String(embUsbZustandText()) + "</td></tr>";
  if (netIstVerbunden())
    s += "<tr><td>Signal</td><td>" + String(netRssi()) + " dBm, Kanal " + String(netKanal()) + "</td></tr>";
  if (!netLetzterFehler().isEmpty())
    s += "<tr><td>Letzter Fehlversuch</td><td>" + esc(netLetzterFehler()) + "</td></tr>";
  s += "<tr><td>OTA</td><td>" +
       String(netOtaMitPasswort() ? "mit Passwort (nur im WLAN), Port 3232; Browser: /update"
                                  : "aus - beim Build kein Passwort gefunden") +
       "</td></tr>";
  s += F("<tr><td>Zugang</td><td>im verbundenen WLAN offen; ueber den Hotspot offen, solange nichts "
         "eingerichtet ist, sonst admin + Web-Passwort</td></tr>");
  s += F("<tr><td>Seiten</td><td><code>/</code>, <code>/info</code>, <code>/bildschirm</code>, "
         "<code>/bildschirm.txt</code>, <code>/wifi</code>, <code>/update</code>, <code>/ringlog</code>; "
         "JSON: <code>/api/v1/state</code>, <code>/api/v1/werte</code>, POST <code>/api/v1/do</code>, "
         "<code>/api/log</code></td></tr>");
  // Dieselben Zeilen wie Konsole "info" und Info-Seite des Displays
  infoZeilen(infoZeileHtml, &s, true);
  s += F("</table><h2>Pinbelegung</h2>");
  embPinsHtml(s, BOARD);
  s += F("<h2>System</h2>");
  s += embSysInfoHtml(FW_VERSION, __DATE__);
  s += fuss();
  server.send(200, "text/html; charset=utf-8", s);
}

// ---- WLAN (/wifi) ----------------------------------------------------------

void handleWifi() {
  if (!zugang()) return;
  const String ssid = netSsid(), ip = netIp(), dns = netDnsStatus();
  const String gespeichert = netGespeicherteSsid(), fehler = netLetzterFehler();
  const String csrf = embCsrfFeld();
  EmbWifiKnownSeite ks;
  ks.formularZusatz = csrf.c_str();
  const String weitere = embWifiKnownAbschnitt<String>(netBekannte(), ks);

  EmbWifiPageInfo i;
  i.titel = "WLAN einrichten";
  i.css = CSS;
  i.version = FW_VERSION;
  i.bauDatum = __DATE__;
  i.verbunden = netIstVerbunden();
  i.ssid = ssid.c_str();
  i.rssi = netRssi();
  i.kanal = netKanal();
  i.ip = ip.c_str();
  i.mdnsName = GERAETE_NAME;
  i.dnsName = dns.c_str();
  i.apAktiv = netIstHotspot() && !netIstVerbunden();
  i.apIp = ip.c_str();
  i.letzterFehler = fehler.c_str();
  i.gespeicherteSsid = gespeichert.c_str();
  i.firmwareNetz = false;  // bewusst keine Zugangsdaten im Abbild
  i.zusatzAbschnitt = weitere.c_str();
  i.scanNachladen = true;
  i.formularZusatz = csrf.c_str();
  i.wpsStatus = netWpsStatus();
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/html; charset=utf-8", embWifiPageHtml<String>(i));
}

// GET holt nur ab (ein GET steckt in jedem <img src>), POST startet
void handleWifiScan() {
  if (!zugang()) return;
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain; charset=utf-8", embWifiScanTextAbholen());
}

void handleWifiScanStart() {
  if (!schreibenErlaubt()) return;
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain; charset=utf-8", embWifiScanStarten());
}

void handleWifiSpeichern() {
  if (!schreibenErlaubt()) return;
  const String ssid = server.arg(EMB_WIFI_FELD_SSID);
  const String passwort = server.arg(EMB_WIFI_FELD_PASSWORT);
  const char *grund = nullptr;
  if (!netZugangSpeichern(ssid, passwort, &grund)) {
    sendeErgebnis("Nicht gespeichert", String(grund ? grund : "unbekannter Fehler") + ".", true, 400);
    return;
  }
  sendeErgebnis("Gespeichert",
                "Zugangsdaten fuer '" + ssid +
                    "' gespeichert. Das Geraet startet neu und ist danach unter " GERAETE_NAME
                    ".local erreichbar; klappt die Verbindung nicht, kommt nach einer Minute der Hotspot \"" +
                    embWifiApSsid(GERAETE_NAME) + "\" zurueck.",
                false);
  logPrintf("[web] WLAN \"%s\" gespeichert - Neustart", ssid.c_str());
  neustartVormerken();
}

void handleWifiReset() {
  if (!schreibenErlaubt()) return;
  netVergessen();
  logLine("[web] gespeichertes Hauptnetz geloescht");
  sendeErgebnis("Geloescht",
                "Das gespeicherte Hauptnetz ist geloescht (weitere Accesspoints bleiben). Ist danach nichts mehr "
                "gespeichert, spannt das Geraet ab dem naechsten Neustart seinen offenen Einrichtungs-Hotspot auf.",
                false);
}

void handleWifiWps() {
  if (!schreibenErlaubt()) return;
  String fehler;
  if (netWpsStarten(fehler))
    sendeErgebnis("WPS gestartet",
                  "Jetzt die WPS-Taste am Router druecken (ca. 2 Minuten). Nach Erfolg speichert das Geraet die "
                  "Daten und startet neu.",
                  false);
  else
    sendeErgebnis("WPS nicht gestartet", fehler, true, 500);
}

void handleWifiKnownAdd() {
  if (!schreibenErlaubt()) return;
  const String ssid = server.arg(EMB_WIFI_FELD_SSID);
  const String passwort = server.arg(EMB_WIFI_FELD_PASSWORT);
  if (const char *problem = netPasswortProblem(passwort)) {
    sendeErgebnis("Nicht gespeichert", String(problem) + ".", true, 400);
    return;
  }
  const EmbWifiKnownErgebnis e = netBekannte().hinzufuegen(ssid.c_str(), passwort.c_str());
  const bool ok = e == EmbWifiKnownErgebnis::Neu || e == EmbWifiKnownErgebnis::Aktualisiert;
  if (ok) netBekannteGeaendert();
  sendeErgebnis(ok ? "Gespeichert" : "Nicht gespeichert",
                "Weiterer Accesspoint '" + ssid + "': " + embWifiKnownText(e) +
                    (ok ? ". Er wird ab dem naechsten Verbindungsaufbau mitversucht." : "."),
                !ok, ok ? 200 : 400);
}

void handleWifiKnownDelete() {
  if (!schreibenErlaubt()) return;
  char ssid[33] = "";
  const int index = server.arg(EMB_WIFI_FELD_INDEX).toInt();
  const bool gelesen = netBekannte().lesen(index, ssid, sizeof(ssid));
  if (!server.hasArg(EMB_WIFI_FELD_INDEX) || !gelesen || !netBekannte().loeschen(index)) {
    sendeErgebnis("Nicht geloescht", "Diesen Eintrag gibt es nicht (mehr).", true, 404);
    return;
  }
  netBekannteGeaendert();
  sendeErgebnis("Geloescht", String("Weiterer Accesspoint '") + ssid + "' geloescht.", false);
}

// ---- Firmware im Browser (/update) ----------------------------------------

bool updateErlaubtStill() { return embWebAuthStill(server, netWebPasswort(), "admin"); }

bool updateZugang() {
  // Firmware aufspielen verlangt IMMER das Web-Passwort, auch im Heimnetz
  return embWebAuthOk(server, netWebPasswort(), "admin");
}

void handleUpdateSeite() {
  if (!updateZugang()) return;
  String s = kopf("Firmware-Update");
  s += F("<div class='card'><p>Eine mit PlatformIO gebaute <code>firmware.bin</code> hochladen. Sie wird in "
         "die gerade nicht laufende Partition geschrieben; erst wenn das Abbild vollstaendig und gueltig ist, "
         "startet das Geraet hinein.</p><p>Platz in der Zielpartition: <b>");
  s += String((unsigned long)(embWebUpdatePlatz() / 1024));
  s += F(" kB</b>, aktuell belegt: ");
  s += String((unsigned long)(ESP.getSketchSize() / 1024));
  s += F(" kB.</p><form method='post' action='/update' enctype='multipart/form-data'>"
         "<label>Datei: <input type='file' name='firmware' accept='.bin' required></label>"
         "<input type='submit' value='Hochladen und neu starten'></form></div>");
  s += fuss();
  server.send(200, "text/html; charset=utf-8", s);
}

void handleUpdateEmpfang() { embWebUpdateEmpfang(server, updateErlaubtStill); }

void handleUpdateFertig() {
  if (!embWebUpdateErlaubt()) {
    updateZugang();  // antwortet mit 401/403
    return;
  }
  const bool ok = embWebUpdateOk();
  String s = kopf(ok ? "Update eingespielt" : "Update fehlgeschlagen");
  if (ok)
    s += F("<p>Das Geraet startet jetzt neu und ist nach ein paar Sekunden wieder erreichbar.</p>");
  else
    s += "<p>Grund: " + esc(String(embWebUpdateFehler())) + "</p><p>Die bisherige Firmware laeuft weiter.</p>";
  s += fuss();
  server.send(ok ? 200 : 500, "text/html; charset=utf-8", s);
  if (ok) embWebUpdateNeustart(server);
}

// ---- Captive Portal ------------------------------------------------------

void handleNichtGefunden() {
  if (embPortalAktiv()) {
    embPortalWeiterleiten(server, "http://" + WiFi.softAPIP().toString() + "/wifi");
    return;
  }
  server.send(404, "text/plain", "nicht gefunden");
}

// ---- Gemeinsame JSON-API /api/v1 ------------------------------------------

const char *apiSsid() {
  static String s;
  s = netSsid();
  return s.isEmpty() ? "-" : s.c_str();
}
const char *apiIp() {
  static String s;
  s = netIp();
  return s.isEmpty() ? "-" : s.c_str();
}
const char *apiUsb() { return embUsbBekannt() ? embUsbZustandText() : "unbekannt"; }
const char *apiTastatur() {
  static char b[160];
  btStatusZeile(b, sizeof(b));
  return b;
}
const char *apiFormat() { return g_einst.format; }
double apiRssi() { return netIstVerbunden() ? (double)netRssi() : NAN; }
double apiLaufzeit() { return (double)(millis() / 1000UL); }
double apiHeapKb() { return (double)(ESP.getFreeHeap() / 1024); }
double apiBaud() { return (double)g_einst.baud; }
double apiZeilen() { return (double)g_term.zeilen(); }
double apiRx() { return (double)uartStatistik().rx; }
double apiTx() { return (double)uartStatistik().tx; }
double apiUeberlauf() { return (double)uartStatistik().ueberlauf; }
bool apiHotspot() { return netIstHotspot(); }

EmbApiWert API_WERTE[14];
EmbApiAktion API_AKTIONEN[6];
EmbApiCfg s_api;

void wertText(EmbApiWert &w, const char *id, const char *name, const char *(*fn)()) {
  w = EmbApiWert();
  w.id = id;
  w.name = name;
  w.typ = EmbApiTyp::TEXT;
  w.text = fn;
}
void wertZahl(EmbApiWert &w, const char *id, const char *name, const char *einheit, double (*fn)()) {
  w = EmbApiWert();
  w.id = id;
  w.name = name;
  w.typ = EmbApiTyp::ZAHL;
  w.einheit = einheit;
  w.zahl = fn;
}
void wertSchalter(EmbApiWert &w, const char *id, const char *name, bool (*fn)()) {
  w = EmbApiWert();
  w.id = id;
  w.name = name;
  w.typ = EmbApiTyp::SCHALTER;
  w.schalter = fn;
}
void aktion(EmbApiAktion &a, const char *id, const char *name, EmbApiTyp typ,
            const char *(*fn)(const EmbApiArg &)) {
  a = EmbApiAktion();
  a.id = id;
  a.name = name;
  a.typ = typ;
  a.ausfuehren = fn;
}

const char *tuSenden(const EmbApiArg &a) {
  if (!a.text) return "Text fehlt";
  uartEingabe(reinterpret_cast<const uint8_t *>(a.text), strlen(a.text));
  uartEingabe(reinterpret_cast<const uint8_t *>(g_einst.enter_crlf ? "\r\n" : "\r"), g_einst.enter_crlf ? 2 : 1);
  return nullptr;
}
const char *tuReset(const EmbApiArg &) {
  g_term.reset();
  g_term.allesGeaendert();
  return nullptr;
}
const char *tuKoppeln(const EmbApiArg &) {
  btKoppeln();
  return nullptr;
}
const char *tuHotspot(const EmbApiArg &) {
  if (netIstVerbunden()) return "Verbindung steht - der Hotspot startet erst, wenn sie fehlt";
  netHotspotStarten();
  return nullptr;
}
const char *tuWps(const EmbApiArg &) {
  static String fehler;
  if (!netWpsStarten(fehler)) return fehler.c_str();
  return nullptr;
}
const char *tuNeustart(const EmbApiArg &) {
  logLine("[api] Neustart angefordert");
  neustartVormerken();
  return nullptr;
}

bool apiEingerichtetJetzt() { return netIstEingerichtet(); }

bool logZugang() { return zugang(); }

}  // namespace

void webBegin() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/info", HTTP_GET, handleInfo);
  server.on("/bildschirm", HTTP_GET, handleBildschirm);
  server.on("/bildschirm.txt", HTTP_GET, handleBildschirmText);
  server.on("/senden", HTTP_POST, handleSenden);
  server.on("/telnet", HTTP_POST, handleTelnet);
  server.on("/wifi", HTTP_GET, handleWifi);
  server.on("/wifi", HTTP_POST, handleWifiSpeichern);
  server.on("/wifi/reset", HTTP_POST, handleWifiReset);
  server.on("/wifi/wps", HTTP_POST, handleWifiWps);
  server.on(EMB_WIFI_PFAD_SCAN_DATEN, HTTP_GET, handleWifiScan);
  server.on(EMB_WIFI_PFAD_SCAN_DATEN, HTTP_POST, handleWifiScanStart);
  server.on("/wifi/known/add", HTTP_POST, handleWifiKnownAdd);
  server.on("/wifi/known/delete", HTTP_POST, handleWifiKnownDelete);
  server.on("/update", HTTP_GET, handleUpdateSeite);
  server.on("/update", HTTP_POST, handleUpdateFertig, handleUpdateEmpfang);

  static EmbLogWebCfg lw;
  lw.pfadJson = "/api/log";
  lw.zugang = logZugang;
  embLogWebBegin(server, lw);

  wertText(API_WERTE[0], "ssid", "WLAN", apiSsid);
  wertText(API_WERTE[1], "ip", "IP-Adresse", apiIp);
  wertZahl(API_WERTE[2], "rssi", "Signal", "dBm", apiRssi);
  wertSchalter(API_WERTE[3], "hotspot", "Eigener Hotspot", apiHotspot);
  wertZahl(API_WERTE[4], "laufzeit", "Laufzeit", "s", apiLaufzeit);
  wertZahl(API_WERTE[5], "heap", "Freier Speicher", "KB", apiHeapKb);
  wertText(API_WERTE[6], "usb", "USB", apiUsb);
  wertText(API_WERTE[7], "tastatur", "BLE-Tastatur", apiTastatur);
  wertZahl(API_WERTE[8], "baud", "Baudrate", "Bd", apiBaud);
  wertText(API_WERTE[9], "format", "Datenformat", apiFormat);
  wertZahl(API_WERTE[10], "zeilen", "Zeilen", nullptr, apiZeilen);
  wertZahl(API_WERTE[11], "rx", "Empfangen", "Byte", apiRx);
  wertZahl(API_WERTE[12], "tx", "Gesendet", "Byte", apiTx);
  wertZahl(API_WERTE[13], "ueberlauf", "UART-Ueberlaeufe", nullptr, apiUeberlauf);
  aktion(API_AKTIONEN[0], "senden", "Text + CR senden", EmbApiTyp::TEXT, tuSenden);
  aktion(API_AKTIONEN[1], "reset", "Terminal zuruecksetzen", EmbApiTyp::KNOPF, tuReset);
  aktion(API_AKTIONEN[2], "koppeln", "BLE-Tastatur koppeln (60 s)", EmbApiTyp::KNOPF, tuKoppeln);
  aktion(API_AKTIONEN[3], "hotspot", "Einrichtungs-Hotspot starten", EmbApiTyp::KNOPF, tuHotspot);
  aktion(API_AKTIONEN[4], "wps", "WPS starten", EmbApiTyp::KNOPF, tuWps);
  aktion(API_AKTIONEN[5], "neustart", "Neu starten", EmbApiTyp::KNOPF, tuNeustart);
  s_api.geraet = GERAETE_NAME;
  s_api.name = "ESP-Terminal";
  s_api.version = FW_VERSION;
  s_api.bauDatum = __DATE__;
  s_api.board = BOARD_NAME;
  s_api.werte = API_WERTE;
  s_api.werteAnzahl = (int)(sizeof(API_WERTE) / sizeof(API_WERTE[0]));
  s_api.aktionen = API_AKTIONEN;
  s_api.aktionenAnzahl = (int)(sizeof(API_AKTIONEN) / sizeof(API_AKTIONEN[0]));
  s_api.pinbelegung = &BOARD;
  s_api.globalRev = embGlobalRev();
  embApiWebStart(server, s_api, netApiPasswort(), true, apiEingerichtetJetzt);

  // Erkennungs-URLs der Betriebssysteme und alles Unbekannte (Captive Portal)
  embPortalRouten(server, handleNichtGefunden);
  // Kopfzeilen GANZ ZULETZT und in EINEM Aufruf (collectHeaders ersetzt die Liste)
  embWebKoepfeSammeln(server);
  server.begin();
  Serial.print("Web: Server laeuft auf Port 80\r\n");
}

void webLoop() {
  server.handleClient();
  if (s_neustart_um != 0 && (int32_t)(millis() - s_neustart_um) >= 0) {
    Serial.flush();
    ESP.restart();
  }
}

#include "net.h"

#include <ESPmDNS.h>
#include <Preferences.h>
#include <WiFi.h>

#include <emb_dnsrev.h>
#include <emb_ota.h>
#include <emb_portal.h>
#include <emb_web_zugang.h>
#include <emb_wifi.h>
#include <emb_wifi_betrieb.h>
#include <emb_wifi_known.h>
#include <emb_wifi_known_nvs.h>
#include <emb_wps.h>

#if __has_include(<esp_terminal_secrets.h>)
#include <esp_terminal_secrets.h>
#endif

#include "anzeige.h"

namespace {

volatile bool s_wps_neustart = false;
// WPS erfolgreich, Speichern gescheitert: KEIN Neustart (Daten waeren weg)
volatile bool s_wps_speicherfehler = false;
bool s_wps_speicherfehler_gemeldet = false;
bool s_mdns = false;
const char *OTA_HINWEIS = "~/bin/claude/config/esp-flash/ota-password";

// Hauptnetz: Namensraum "wlan", Schluessel ssid/pass
const char *NVS_HAUPT = "wlan";
constexpr int WEITERE_MAX = 5;

EmbWifiKnownOrdnung bekannteOrdnung() {
  EmbWifiKnownOrdnung o;
  o.namensraum = "wlan-weitere";
  o.maximal = WEITERE_MAX;
  return o;
}
EmbKvPreferences s_bekannte_nvs("wlan-weitere");
EmbWifiKnown s_bekannte(s_bekannte_nvs, bekannteOrdnung());

// Speicher der Netzliste, auf die emb_wifi_betrieb per Zeiger zugreift
char s_haupt_ssid[33];
char s_haupt_pass[65];
EmbWifiNetz s_netze[1 + WEITERE_MAX];
EmbWifiKnownPuffer s_bekannte_puffer[WEITERE_MAX];
int s_netze_anzahl = 0;
String s_ap_ssid;
String s_ap_pass;
bool s_liste_geaendert = false;

String nvsLesen(const char *schluessel) {
  Preferences nvs;
  // Schreibend oeffnen: lesend meldet der Kern einen nie angelegten
  // Namensraum bei jedem Aufruf als Fehler (emb_wifi_known_nvs.h).
  if (!nvs.begin(NVS_HAUPT, false)) return "";
  String s = nvs.isKey(schluessel) ? nvs.getString(schluessel, "") : String();
  nvs.end();
  return s;
}

// Laeuft im Ereignis-Task des WLAN-Treibers: nur speichern und vormerken
void wpsErfolg(const char *ssid, const char *pass) {
  if (netZugangSpeichern(String(ssid), String(pass)))
    s_wps_neustart = true;
  else
    s_wps_speicherfehler = true;
}

// Waehrend eines OTA-Uploads: nichts mehr zeichnen, was den Flash-Schreiber
// ausbremst, und auf dem Display sagen, was passiert.
void otaVorbereiten() { Serial.print("[ota] Upload beginnt\r\n"); }

void startMdnsUndOta() {
  if (s_mdns) return;
  s_mdns = true;
  if (MDNS.begin(GERAETE_NAME)) MDNS.addService("http", "tcp", 80);
  // Ohne Passwort startet die Bibliothek den Dienst NICHT
#if defined(ESP_TERMINAL_OTA_PASS)
  otaBegin(GERAETE_NAME, ESP_TERMINAL_OTA_PASS, OTA_HINWEIS, otaVorbereiten);
#else
  otaBegin(GERAETE_NAME, nullptr, OTA_HINWEIS, otaVorbereiten);
#endif
}

void beiVerbindung(int) {
  startMdnsUndOta();
  dnsReverseRefresh();
  Serial.printf("WLAN: verbunden mit \"%s\", %d dBm, Kanal %d, IP %s\r\n", WiFi.SSID().c_str(),
                (int)WiFi.RSSI(), (int)WiFi.channel(), WiFi.localIP().toString().c_str());
  Serial.printf("Name (mDNS):        %s.local\r\n", GERAETE_NAME);
  Serial.printf("Name (Reverse-DNS): %s\r\n", netDnsStatus().c_str());
}

// Hauptnetz aus dem NVS, dahinter die weiteren Accesspoints
int netzeAufbauen() {
  int n = 0;
  const String ssid = netGespeicherteSsid();
  if (!ssid.isEmpty()) {
    strlcpy(s_haupt_ssid, ssid.c_str(), sizeof(s_haupt_ssid));
    strlcpy(s_haupt_pass, nvsLesen("pass").c_str(), sizeof(s_haupt_pass));
    s_netze[0] = EmbWifiNetz();
    s_netze[0].ssid = s_haupt_ssid;
    s_netze[0].passwort = s_haupt_pass;
    s_netze[0].quelle = "Geraetespeicher";
    n = 1;
  }
  s_netze_anzahl = embWifiKnownAnhaengen(s_bekannte, s_bekannte_puffer, WEITERE_MAX, s_netze, n,
                                         (int)(sizeof(s_netze) / sizeof(s_netze[0])));
  return s_netze_anzahl;
}

}  // namespace

String netGespeicherteSsid() { return nvsLesen("ssid"); }
EmbWifiKnown &netBekannte() { return s_bekannte; }
bool netIstEingerichtet() { return !netGespeicherteSsid().isEmpty() || s_bekannte.anzahl() > 0; }

// WPA2: leer (offen), 8..63 Zeichen oder 64 Hex-Ziffern
const char *netPasswortProblem(const String &pw) {
  const size_t n = pw.length();
  if (n == 0 || (n >= 8 && n <= 63)) return nullptr;
  if (n == 64) {
    for (size_t i = 0; i < n; i++)
      if (!isxdigit((unsigned char)pw[i])) return "Passwort mit 64 Zeichen muss ein Hex-Schluessel sein (0-9, a-f)";
    return nullptr;
  }
  return "WPA-Passwort: leer (offenes Netz), 8..63 Zeichen oder 64 Hex-Ziffern";
}

// Geprueft durch Zuruecklesen (putString() liefert beim leeren Passwort 0)
bool netZugangSpeichern(const String &ssid, const String &passwort, const char **grund) {
  const char *dummy = nullptr;
  const char *&g = grund != nullptr ? *grund : dummy;
  g = nullptr;
  if (ssid.isEmpty() || ssid.length() > 32) {
    g = "SSID 1..32 Zeichen";
    return false;
  }
  if (netPasswortProblem(passwort) != nullptr) {
    g = netPasswortProblem(passwort);
    return false;
  }
  Preferences nvs;
  if (!nvs.begin(NVS_HAUPT, false)) {
    g = "Geraetespeicher (NVS) laesst sich nicht oeffnen";
    return false;
  }
  nvs.putString("ssid", ssid);
  nvs.putString("pass", passwort);
  const bool ok = nvs.getString("ssid", "") == ssid && nvs.getString("pass", "") == passwort;
  nvs.end();
  if (!ok) g = "Schreiben in den Geraetespeicher (NVS) fehlgeschlagen";
  return ok;
}

void netVergessen() {
  Preferences nvs;
  if (nvs.begin(NVS_HAUPT, false)) {
    nvs.clear();
    nvs.end();
  }
}

const char *netWebPasswort() {
#if defined(ESP_TERMINAL_WEB_PASS)
  return ESP_TERMINAL_WEB_PASS;
#else
  return "";
#endif
}

// Seit 2026-09-20 ein gemeinsames API-Passwort aller Projekte; fehlt es,
// gilt das Web-Passwort.
const char *netApiPasswort() {
#if defined(ESP_TERMINAL_API_PASS)
  return ESP_TERMINAL_API_PASS;
#else
  return netWebPasswort();
#endif
}

bool netOtaMitPasswort() {
#if defined(ESP_TERMINAL_OTA_PASS)
  return true;
#else
  return false;
#endif
}

bool netOtaLaeuft() { return otaInProgress(); }

bool netHotspotMitPasswort() { return embWebApPasswort(netIstEingerichtet(), netWebPasswort())[0] != '\0'; }

bool netWpsStarten(String &fehler) {
  s_wps_speicherfehler = false;
  s_wps_speicherfehler_gemeldet = false;
  return embWpsStart(wpsErfolg, GERAETE_NAME, fehler);
}

const char *netWpsStatus() {
  if (s_wps_speicherfehler)
    return "WPS erfolgreich, aber Speichern im Geraet fehlgeschlagen - nicht neu gestartet; "
           "Zugangsdaten bitte ueber /wifi oder die Konsole eingeben";
  return embWpsStatus();
}

void netHotspotStarten() { embWifiBetriebHotspotStarten(); }

// Nicht direkt im Web-Handler uebernehmen: ein Verbindungsumbau mitten in
// einem Handler brachte ein ESP32-C3 zum Absturz (global emb_wifi_betrieb.h).
void netBekannteGeaendert() { s_liste_geaendert = true; }

void netBegin() {
  const int n = netzeAufbauen();
  // Hotspot: Name plus Kennung, offen bis eingerichtet, danach mit dem
  // gemeinsamen Web-Passwort (emb_web_zugang.h).
  const bool eingerichtet = n > 0;
  s_ap_ssid = embWifiApSsid(GERAETE_NAME);
  bool untauglich = false;
  const char *ap_pass = embWebApPasswort(eingerichtet, netWebPasswort(), &untauglich);
  s_ap_pass = ap_pass ? ap_pass : "";
  if (eingerichtet && untauglich)
    Serial.print("WLAN: Web-Passwort fehlt oder hat nicht 8..63 Zeichen - der Hotspot bleibt offen, "
                 "die Weboberflaeche ist ueber ihn gesperrt.\r\n");

  EmbWifiBetriebCfg cfg;
  cfg.hostname = GERAETE_NAME;
  cfg.netze = s_netze;
  cfg.anzahl = n;
  cfg.versuchMs = 15000;
  cfg.startMitScan = true;
  // Ohne Zugangsdaten sofort der Einrichtungs-Hotspot, sonst nach 1 min
  cfg.hotspotNachMs = eingerichtet ? 60000 : 1;
  cfg.hotspotRundePauseMs = 180000;
  cfg.hotspotNutzerSchonen = true;
  cfg.apSsid = s_ap_ssid.c_str();
  cfg.apPasswort = ap_pass;
  cfg.hotspotAn = [] { embPortalStart(); };
  cfg.hotspotAus = [] { embPortalStop(); };
  cfg.verbunden = beiVerbindung;
  Serial.printf("WLAN: %d bekannte(s) Netz(e), Aufbau im Hintergrund\r\n", n);
  embWifiBetriebStart(cfg);
}

void netLoop() {
  if (s_liste_geaendert) {
    s_liste_geaendert = false;
    embWifiBetriebNetzeNachreichen(s_netze, netzeAufbauen());
  }
  embWifiBetriebPoll();
  embPortalPoll();
  otaPoll();
  if (s_wps_speicherfehler && !s_wps_speicherfehler_gemeldet) {
    s_wps_speicherfehler_gemeldet = true;
    Serial.printf("WPS: %s\r\n", netWpsStatus());
  }
  if (s_wps_neustart) {
    Serial.print("WPS: Zugangsdaten gespeichert - Neustart, um zu verbinden.\r\n");
    Serial.flush();
    delay(300);
    ESP.restart();
  }
}

bool netIstVerbunden() { return WiFi.status() == WL_CONNECTED; }
bool netIstHotspot() { return embWifiBetriebHotspot(); }

String netSsid() {
  if (netIstVerbunden()) return WiFi.SSID();
  return netIstHotspot() ? s_ap_ssid : String("");
}

String netIp() {
  if (netIstVerbunden()) return WiFi.localIP().toString();
  return netIstHotspot() ? WiFi.softAPIP().toString() : String("");
}

String netHostname() { return String(GERAETE_NAME) + ".local"; }
int netRssi() { return netIstVerbunden() ? WiFi.RSSI() : 0; }
int netKanal() { return netIstVerbunden() ? (int)WiFi.channel() : 0; }
String netDnsStatus() { return String(dnsReverseStatus()); }
String netLetzterFehler() { return String(embWifiBetriebLetzterFehler()); }

String netQrPasswort() {
  if (!netIstVerbunden()) return netIstHotspot() ? s_ap_pass : String("");
  // WiFi.psk() ist nach einem Aufbau ueber BSSID/Kanal nicht zuverlaessig
  // gefuellt (kangoo-display 2026-09-20): Rueckfall auf die eigene Liste.
  String pw = WiFi.psk();
  if (pw.isEmpty()) {
    const String ssid = WiFi.SSID();
    for (int i = 0; i < s_netze_anzahl; ++i)
      if (s_netze[i].ssid && ssid == s_netze[i].ssid) return String(s_netze[i].passwort ? s_netze[i].passwort : "");
  }
  return pw;
}

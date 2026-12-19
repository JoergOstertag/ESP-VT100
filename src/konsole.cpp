#include "konsole.h"

#include <Arduino.h>
#include <emb_console.h>
#include <emb_coredump.h>
#include <emb_global_rev.h>
#include <emb_log.h>
#include <emb_mac.h>
#include <emb_wifi.h>
#include <emb_wifi_dialog.h>
#include <emb_wifi_known.h>

#include "anzeige.h"
#include "bt_tastatur.h"
#include "config.h"
#include "einstellungen.h"
#include "info.h"
#include "konfig.h"
#include "net.h"
#include "telnet_client.h"
#include "uart_term.h"

namespace {

constexpr uint8_t STRG_KLAMMER = 0x1D;  // Strg-]
char s_puffer[128];
EmbConsoleLine s_zeile(s_puffer, sizeof(s_puffer));
bool s_tastatur = false;
bool s_wifi_menue = false;

void zeileAus(const char *z, void *) {
  Serial.print(z);
  Serial.print("\r\n");
}

// Testbild fuer die aelteren Emulationen: Titel, ein Rahmen, dessen Ecken
// und Kanten per Cursoradresse der Emulation gesetzt werden, Umlaute und
// je Emulation ihre Besonderheit. Geht durch denselben Parser wie die
// Daten vom UART -- prueft also am Geraet auch deren Sequenzen.
void testbildEinfach(vt::Emulation e) {
  vt::Terminal &t = g_term;
  const vt::EmulationInfo &info = vt::EMULATIONEN[(int)e];
  char b[96];
  const char *loeschen = vt::loeschSequenz(e);
  if (loeschen == nullptr) {  // TTY: keine Adresse, nur Zeilen
    snprintf(b, sizeof(b), "\r\nESP-VT100 Testbild: %s (%u)\r\n", info.titel, (unsigned)info.jahr);
    t.feed(b);
    t.feed("Nur druckbare Zeichen, CR, LF, BS, HT und BEL.\r\n");
    t.feed("Tab:\t|\t|\t|  Ruecktaste: abc\x08\x08XY\r\n");
    t.feed("UTF-8: \xc3\xa4\xc3\xb6\xc3\xbc \xc3\x84\xc3\x96\xc3\x9c \xc3\x9f\r\n");
    for (int s = 0; s < 8; ++s) t.feed("1234567890");
    t.feed("\r\n");
    return;
  }
  auto gehe = [&](int z, int s) {
    char seq[16];
    if (vt::cursorSequenz(e, z, s, seq, sizeof(seq))) t.feed(seq);
  };
  t.feed(loeschen);
  snprintf(b, sizeof(b), "ESP-VT100 Testbild: %s (%u), TERM=%s", info.titel, (unsigned)info.jahr, info.term);
  t.feed(b);
  // Rahmen Zeile 2..8, Spalte 0..49, Kanten Zeichen fuer Zeichen adressiert
  const int oben = 2, unten = 8, rechts = 49;
  for (int s = 0; s <= rechts; ++s) {
    const char c = (s == 0 || s == rechts) ? '+' : '-';
    gehe(oben, s);
    t.feed(c == '+' ? "+" : "-");
    gehe(unten, s);
    t.feed(c == '+' ? "+" : "-");
  }
  for (int z = oben + 1; z < unten; ++z) {
    gehe(z, 0);
    t.feed("|");
    gehe(z, rechts);
    t.feed("|");
  }
  gehe(oben + 2, 3);
  t.feed("Rahmen per Cursoradresse gezeichnet");
  gehe(oben + 3, 3);
  t.feed("UTF-8: \xc3\xa4\xc3\xb6\xc3\xbc \xc3\x84\xc3\x96\xc3\x9c \xc3\x9f");
  gehe(oben + 4, 3);
  switch (e) {
    case vt::Emulation::VT52:
      t.feed("Grafik (ESC F): \x1b" "Fafghjk~ lnprs tuvw\x1b" "G");
      break;
    case vt::Emulation::HZ1500:
      t.feed("~\x19halbhell (Hintergrund)~\x1f normal");
      break;
    case vt::Emulation::ADM3A:
      t.feed("Bewegung: ^K hoch ^J runter ^H links ^L rechts");
      break;
    default:
      break;
  }
  gehe(unten + 2, 0);
  for (int s = 0; s < 8; ++s) t.feed("1234567890");
}

// Testbild: geht durch denselben Parser wie die Daten vom UART.
void testbild() {
  vt::Terminal &t = g_term;
  if (t.emulation() != vt::Emulation::VT100) {
    testbildEinfach(t.emulation());
    return;
  }
  t.feed("\x1b[0m\x1b[2J\x1b[H");
  t.feed("\x1b[1mESP-Terminal Testbild\x1b[0m  (" FW_NAME " " FW_VERSION ")\r\n\r\n");
  for (int i = 0; i < 8; ++i) {
    char b[48];
    snprintf(b, sizeof(b), "\x1b[%dm %d \x1b[0m", 40 + i, i);
    t.feed(b);
  }
  t.feed("  ");
  for (int i = 0; i < 8; ++i) {
    char b[48];
    snprintf(b, sizeof(b), "\x1b[%dm %d \x1b[0m", 100 + i, i + 8);
    t.feed(b);
  }
  t.feed("\r\n");
  for (int i = 0; i < 8; ++i) {
    char b[48];
    snprintf(b, sizeof(b), "\x1b[%dmFarbe%d \x1b[1mhell\x1b[0m ", 30 + i, i);
    t.feed(b);
  }
  t.feed("\r\n\r\n\x1b[1mfett\x1b[0m \x1b[4munterstrichen\x1b[0m \x1b[7minvers\x1b[0m "
         "\x1b[2mhalbhell\x1b[0m \x1b[5mblinkend\x1b[0m\r\n\r\n");
  t.feed("\x1b(0lqqqqqqqqqqwqqqqqqqqqqk\r\nx\x1b(B DEC-Grafik\x1b(0x\x1b(B          \x1b(0x\r\n"
         "tqqqqqqqqqqnqqqqqqqqqqu\r\nmqqqqqqqqqqvqqqqqqqqqqj\x1b(B\r\n\r\n");
  t.feed("UTF-8: \xc3\xa4\xc3\xb6\xc3\xbc \xc3\x84\xc3\x96\xc3\x9c \xc3\x9f \xc2\xb0 \xc2\xb1 "
         "\xe2\x94\x8c\xe2\x94\x80\xe2\x94\x90 \xe2\x96\x91\xe2\x96\x92\xe2\x96\x93\xe2\x96\x88\r\n\r\n");
  for (int s = 0; s < 8; ++s) t.feed("1234567890");
  t.feed("\r\n");
}

void hilfeZeile(const char *befehl, const char *text) { Serial.printf("  %-22s # %s\r\n", befehl, text); }

bool istWort(const char *a, const char *b) { return strcasecmp(a, b) == 0; }

// "telnet"                 Zustand
// "telnet <host> [port]"   Ziel speichern und verbinden
// "telnet verbinden"       zum gespeicherten Ziel verbinden
// "telnet auto an|aus"     beim Start/nach Abbruch selbst verbinden
void telnetBefehl(char *arg) {
  if (*arg == 0) {
    char z[128];
    telnetZustand(z, sizeof(z));
    zeileAus(z, nullptr);
    return;
  }
  char *zweites = strchr(arg, ' ');
  if (zweites) {
    *zweites++ = 0;
    while (*zweites == ' ') ++zweites;
  } else {
    zweites = arg + strlen(arg);
  }
  if (istWort(arg, "auto")) {
    if (!istWort(zweites, "an") && !istWort(zweites, "aus")) {
      Serial.print("telnet auto an|aus\r\n");
      return;
    }
    g_einst.telnet_auto = istWort(zweites, "an");
    einstellungenSpeichern();
    Serial.printf("Telnet automatisch: %s\r\n", g_einst.telnet_auto ? "an" : "aus");
    return;
  }
  if (istWort(arg, "verbinden")) {
    telnetVerbinden();
    return;
  }
  if (!einstellungenHostGueltig(arg)) {
    Serial.print("Server: IP-Adresse oder Name (Buchstaben, Ziffern, . - : _)\r\n");
    return;
  }
  long port = TELNET_PORT_VORGABE;
  if (*zweites) {
    port = atol(zweites);
    if (port < 1 || port > 65535) {
      Serial.print("Port 1..65535 erwartet\r\n");
      return;
    }
  }
  einstellungenText(g_einst.telnet_host, sizeof(g_einst.telnet_host), arg);
  g_einst.telnet_port = (uint16_t)port;
  einstellungenSpeichern();
  telnetVerbinden();
}

// ---- WLAN-Menue und -Dialog (emb_wifi_dialog.h) ---------------------------
// "wifi" ist ein kleines Menue (Regel "Namenskollision: ein Befehl, kleines
// Menue"). Solange Menue oder Dialog laufen, sind Eingaben KEINE Befehle.

const char *dialogHauptnetz(void *, const char *ssid, const char *pass) {
  const char *grund = nullptr;
  if (!netZugangSpeichern(String(ssid), String(pass), &grund)) return grund;
  Serial.print("Hauptnetz gespeichert. Board startet neu, um zu verbinden.\r\n");
  Serial.flush();
  delay(300);
  ESP.restart();
  return nullptr;
}

const char *dialogWeiterer(void *, const char *ssid, const char *pass) {
  if (const char *problem = netPasswortProblem(String(pass))) return problem;
  const EmbWifiKnownErgebnis e = netBekannte().hinzufuegen(ssid, pass);
  if (e == EmbWifiKnownErgebnis::Neu || e == EmbWifiKnownErgebnis::Aktualisiert) {
    netBekannteGeaendert();
    return nullptr;
  }
  return embWifiKnownText(e);
}

EmbWifiDialog &wifiDialog() {
  static EmbWifiDialogRueckrufe r;
  r.ausgabe = embWifiDialogSerial;
  r.hauptnetz = dialogHauptnetz;
  r.weiterer = dialogWeiterer;
  static EmbWifiDialog d(r);
  return d;
}

void wifiMenue() {
  Serial.print("\r\nWLAN einrichten:\r\n"
               "  1  Netze suchen und Zugangsdaten eingeben (Haupt- oder weiteres Netz)\r\n"
               "  2  WPS starten (Taste am Router druecken)\r\n"
               "  3  gespeichertes Hauptnetz vergessen\r\n"
               "  4  eigenen Hotspot starten (Captive Portal)\r\n"
               "  5  Zugangsdaten eingeben OHNE Suche (Name bekannt/verstecktes Netz)\r\n"
               "Auswahl (leer = abbrechen): ");
  s_wifi_menue = true;
}

void wifiMenueZeile(const char *z) {
  s_wifi_menue = false;
  if (*z == 0) {
    Serial.print("Abgebrochen.\r\n");
  } else if (!strcmp(z, "1")) {
    embWifiDialogScan(Serial, wifiDialog());
    wifiDialog().start();
  } else if (!strcmp(z, "2")) {
    String fehler;
    if (!netWpsStarten(fehler)) Serial.printf("WPS: nicht gestartet - %s\r\n", fehler.c_str());
  } else if (!strcmp(z, "3")) {
    netVergessen();
    Serial.print("Gespeichertes Hauptnetz geloescht (weitere Accesspoints bleiben).\r\n");
  } else if (!strcmp(z, "4")) {
    if (netIstVerbunden())
      Serial.print("Verbindung steht - der Hotspot startet erst, wenn sie fehlt.\r\n");
    else
      netHotspotStarten();
  } else if (!strcmp(z, "5")) {
    // Ohne Scan: der scheitert, solange ein Verbindungsversuch laeuft
    wifiDialog().startOhneScan();
  } else {
    Serial.print("Bitte 1 bis 5 (leer = abbrechen): ");
    s_wifi_menue = true;
  }
}

// "einst" = Liste, "einst <name> <wert>" = setzen, "einst <name>" = weiter
void einstBefehl(char *arg) {
  char w[24];
  if (*arg == 0) {
    for (int i = 0; i < konfigAnzahl(); ++i) {
      konfigWert(i, w, sizeof(w));
      Serial.printf("  %-10s %-14s %s\r\n", konfigKurz(i), konfigName(i), w);
    }
    Serial.print("einst <name> <wert> setzt, einst <name> schaltet weiter\r\n");
    return;
  }
  char *wert = strchr(arg, ' ');
  if (wert) {
    *wert++ = 0;
    while (*wert == ' ') ++wert;
  }
  const int i = konfigSuchen(arg);
  if (i < 0) {
    Serial.printf("Unbekannt: %s (\"einst\" zeigt alle)\r\n", arg);
    return;
  }
  if (wert == nullptr || *wert == 0) {
    konfigSchritt(i, +1);
  } else if (const char *fehler = konfigSetzen(i, wert)) {
    Serial.printf("%s: %s\r\n", konfigName(i), fehler);
  }
}

void befehl(char *z) {
  // Leerzeichen am Ende entfernen: "format 7E1 " oder "utf8 an " sollen
  // genauso wirken wie ohne (Vergleiche sind exakt, siehe istWort()).
  size_t l = strlen(z);
  while (l > 0 && z[l - 1] == ' ') z[--l] = 0;
  // Fuehrende Leerzeichen ebenso
  while (*z == ' ') ++z;
  // Wort und Argument trennen
  char *arg = strchr(z, ' ');
  if (arg) {
    *arg++ = 0;
    while (*arg == ' ') ++arg;
  } else {
    arg = z + strlen(z);
  }

  if (*z == 0 || istWort(z, "help") || istWort(z, "h")) {
    konsoleHilfe();
  } else if (istWort(z, "info") || istWort(z, "i")) {
    konsoleInfo();
  } else if (istWort(z, "baud")) {
    if (*arg) {
      const long b = atol(arg);
      if (b < (long)VT_BAUD_MIN || b > (long)VT_BAUD_MAX) {
        Serial.printf("Baudrate %lu..%lu erwartet\r\n", VT_BAUD_MIN, VT_BAUD_MAX);
        return;
      }
      g_einst.baud = (uint32_t)b;
      einstellungenSpeichern();
      uartStart();
    }
    Serial.printf("Baudrate: %lu\r\n", (unsigned long)g_einst.baud);
  } else if (istWort(z, "format")) {
    if (*arg) {
      if (einstellungenFormatCode(arg) == 0) {
        Serial.print("Format unbekannt (8N1 8N2 8E1 8O1 7N1 7E1 7O1 7E2)\r\n");
        return;
      }
      for (int i = 0; i < 3; ++i) g_einst.format[i] = (char)toupper((unsigned char)arg[i]);
      g_einst.format[3] = 0;
      einstellungenSpeichern();
      uartStart();
    }
    Serial.printf("Format: %s\r\n", g_einst.format);
  } else if (istWort(z, "zeilen")) {
    if (*arg) {
      const int n = atoi(arg);
      if (n < vt::MIN_ZEILEN || n > vt::MAX_ZEILEN) {
        Serial.printf("Zeilen %d..%d erwartet\r\n", vt::MIN_ZEILEN, vt::MAX_ZEILEN);
        return;
      }
      g_einst.zeilen = (uint8_t)n;
      einstellungenSpeichern();
      g_term.groesse(VT_SPALTEN, n);
      anzeigeAllesNeu(g_term);
    }
    Serial.printf("Zeilen: %d (Zeichenhoehe %d px)\r\n", g_term.zeilen(), LCD_HEIGHT / g_term.zeilen());
  } else if (istWort(z, "utf8")) {
    if (istWort(arg, "an") || istWort(arg, "aus")) {
      g_einst.utf8 = istWort(arg, "an");
      einstellungenSpeichern();
      g_term.utf8(g_einst.utf8);
    } else if (*arg) {
      Serial.print("utf8 an|aus\r\n");
      return;
    }
    Serial.printf("UTF-8: %s (aus = Latin-1)\r\n", g_einst.utf8 ? "an" : "aus");
  } else if (istWort(z, "hell")) {
    if (*arg) {
      const int p = atoi(arg);
      if (p < 1 || p > 100) {
        Serial.print("Helligkeit 1..100 erwartet\r\n");
        return;
      }
      g_einst.helligkeit = (uint8_t)p;
      einstellungenSpeichern();
      anzeigeHelligkeit(g_einst.helligkeit);
    }
    Serial.printf("Helligkeit: %d %%\r\n", g_einst.helligkeit);
  } else if (istWort(z, "emulation") || istWort(z, "emu")) {
    if (*arg) {
      vt::Emulation e;
      if (!vt::emulationAusName(arg, e)) {
        Serial.printf("Emulation \"%s\" unbekannt -- \"emulation\" zeigt alle\r\n", arg);
        return;
      }
      g_einst.emulation = (uint8_t)e;
      einstellungenSpeichern();
      g_term.emulation(e);
      anzeigeAllesNeu(g_term);
    }
    // Liste in historischer Reihenfolge, aktive markiert
    for (int i = 0; i < (int)vt::Emulation::ANZAHL; ++i) {
      const vt::EmulationInfo &x = vt::EMULATIONEN[i];
      Serial.printf("  %c %-7s %4u  %-36s TERM=%s\r\n", i == (int)g_term.emulation() ? '*' : ' ', x.name,
                    (unsigned)x.jahr, x.titel, x.term);
    }
  } else if (istWort(z, "reset")) {
    g_term.reset();
    anzeigeAllesNeu(g_term);
    Serial.print("Terminal zurueckgesetzt (wie ESC c)\r\n");
  } else if (istWort(z, "test")) {
    testbild();
    Serial.print("Testbild gezeichnet\r\n");
  } else if (istWort(z, "senden")) {
    uartEingabe(reinterpret_cast<const uint8_t *>(arg), strlen(arg));
    if (g_einst.enter_crlf)
      uartEingabe(reinterpret_cast<const uint8_t *>("\r\n"), 2);
    else
      uartEingabe(reinterpret_cast<const uint8_t *>("\r"), 1);
    Serial.printf("gesendet an %s: \"%s\" + %s\r\n", telnetVerbunden() ? "Telnet" : "UART", arg,
                  g_einst.enter_crlf ? "CR LF" : "CR");
  } else if (istWort(z, "tastatur")) {
    s_tastatur = true;
    Serial.printf("Tastatur-Modus: alle Eingaben gehen an %s.\r\n"
                  "Zurueck zur Konsole mit Strg-]\r\n",
                  telnetVerbunden() ? "den Telnet-Server" : "die Terminal-Schnittstelle");
  } else if (istWort(z, "telnet")) {
    telnetBefehl(arg);
  } else if (istWort(z, "trennen")) {
    telnetTrennen();
  } else if (istWort(z, "mitlesen")) {
    if (istWort(arg, "an") || istWort(arg, "aus")) uartMitlesen(istWort(arg, "an"));
    Serial.printf("Mitlesen: %s\r\n", uartMitlesenAktiv() ? "an" : "aus");
  } else if (istWort(z, "seite")) {
    if (istWort(arg, "terminal"))
      anzeigeSeite(Seite::TERMINAL);
    else if (istWort(arg, "info"))
      anzeigeSeite(Seite::INFO);
    else if (istWort(arg, "einst"))
      anzeigeSeite(Seite::EINST);
    else if (istWort(arg, "wlan"))
      anzeigeSeite(Seite::WLAN);
    else if (istWort(arg, "stecker"))
      anzeigeSeite(Seite::STECKER);
    else if (*arg == 0)
      anzeigeSeiteWeiter(+1);
    else {
      Serial.print("seite [terminal|info|einst|wlan|stecker]\r\n");
      return;
    }
    Serial.printf("Display zeigt: %s\r\n", anzeigeSeitenName(anzeigeSeite()));
  } else if (istWort(z, "bt")) {
    // Unterbefehl und Wert trennen
    char *wert = strchr(arg, ' ');
    if (wert) {
      *wert++ = 0;
      while (*wert == ' ') ++wert;
    } else {
      wert = arg + strlen(arg);
    }
    if (istWort(arg, "koppeln")) {
      btKoppeln();
    } else if (istWort(arg, "vergessen")) {
      btVergessen();
      Serial.print("Kopplungen werden geloescht\r\n");
      return;
    } else if (istWort(arg, "layout")) {
      if (istWort(wert, "de") || istWort(wert, "us")) {
        g_einst.layout_us = istWort(wert, "us");
        einstellungenSpeichern();
      } else if (*wert) {
        Serial.print("bt layout de|us\r\n");
        return;
      }
    } else if (istWort(arg, "roh")) {
      if (istWort(wert, "an") || istWort(wert, "aus")) btRoh(istWort(wert, "an"));
      Serial.printf("Rohe Tastenberichte: %s\r\n", btRohAktiv() ? "an" : "aus");
      return;
    } else if (*arg) {
      Serial.print("bt [koppeln|vergessen|layout de|us|roh an|aus]\r\n");
      return;
    }
    char b[160];
    btStatusZeile(b, sizeof(b));
    Serial.printf("%s\r\n", b);
  } else if (istWort(z, "einst") || istWort(z, "e")) {
    einstBefehl(arg);
  } else if (istWort(z, "wifi") || istWort(z, "w")) {
    if (*arg == 0) {
      wifiMenue();
      return;
    }
    // "wifi [-h] <SSID> <Passwort>" in einer Zeile (emb_wlan_setzen.py).
    // Die Zeile enthaelt das Passwort: sie wird nirgends protokolliert.
    bool haupt = false;
    if (strncmp(arg, "-h ", 3) == 0) {
      haupt = true;
      arg += 3;
    }
    if (const char *fehler = wifiDialog().einzeiler(arg, haupt)) {
      Serial.printf("WLAN: %s\r\n", fehler);
      Serial.print("wifi <SSID> <Passwort>      - Namen mit Leerzeichen in \"\"\r\n"
                   "wifi -h <SSID> <Passwort>   - als Hauptnetz\r\n");
    }
  } else if (istWort(z, "netze") || istWort(z, "n")) {
    String t;
    embWifiKnownListeText(netBekannte(), t);
    Serial.print(t);
  } else if (istWort(z, "netzweg")) {
    String t;
    bool weg = false;
    embWifiKnownLoeschenText(netBekannte(), atoi(arg), t, &weg);
    Serial.print(t);
    if (weg) netBekannteGeaendert();
  } else if (istWort(z, "coredump")) {
    static char b[1024];
    embCoredumpText(b, sizeof(b));
    Serial.print(b);
  } else if (istWort(z, "coredumpweg")) {
    Serial.print(embCoredumpLoeschen() ? "Core Dump geloescht.\r\n" : "Core Dump: nichts geloescht.\r\n");
  } else if (istWort(z, "neustart")) {
    Serial.print("Neustart ...\r\n");
    Serial.flush();
    delay(100);
    ESP.restart();
  } else {
    Serial.printf("Unbekannter Befehl \"%s\" -- \"help\" zeigt alle\r\n", z);
  }
}

}  // namespace

void konsoleHilfe() {
  Serial.print("\r\nBefehle (ganzes Wort, mit Enter abschliessen):\r\n");
  hilfeZeile("help, h, Enter", "diese Hilfe");
  hilfeZeile("info, i", "Firmware, Board, Einstellungen, Zaehler, Pinbelegung");
  hilfeZeile("baud 9600", "Baudrate der Terminal-Schnittstelle (wird gespeichert)");
  hilfeZeile("format 7E1", "Datenformat: 8N1 8N2 8E1 8O1 7N1 7E1 7O1 7E2");
  hilfeZeile("zeilen 40", "Zeilenzahl 10..40 (24 = VT100, 13 px hoch)");
  hilfeZeile("utf8 aus", "Eingang als Latin-1 statt UTF-8 lesen");
  hilfeZeile("hell 60", "Helligkeit der Beleuchtung in Prozent");
  hilfeZeile("emulation vt52", "Emulation waehlen (ohne Wort: Liste, gespeichert)");
  hilfeZeile("reset", "Terminal zuruecksetzen (wie ESC c)");
  hilfeZeile("test", "Testbild: Farben, Attribute, Linien, Umlaute");
  hilfeZeile("senden ls -l", "Text + Enter an die Quelle (UART/Telnet) senden");
  hilfeZeile("tastatur", "Tastatur an die Quelle (UART/Telnet), Strg-] beendet");
  hilfeZeile("telnet 192.168.1.5 23", "Telnet-Ziel speichern und verbinden (Port: 23)");
  hilfeZeile("telnet verbinden", "zum gespeicherten Ziel verbinden");
  hilfeZeile("telnet auto an", "beim Start und nach Abbruch selbst verbinden");
  hilfeZeile("trennen", "Telnet-Verbindung beenden (UART ist wieder Quelle)");
  hilfeZeile("mitlesen an", "empfangene Bytes lesbar hier mitschreiben");
  hilfeZeile("bt", "BLE-Tastatur: Zustand, Zahl der Kopplungen, Belegung");
  hilfeZeile("bt koppeln", "60 s Kopplungsmodus fuer eine neue BLE-Tastatur");
  hilfeZeile("bt vergessen", "alle gekoppelten Tastaturen loeschen");
  hilfeZeile("bt layout us", "Tastenbelegung de (Vorgabe) oder us, gespeichert");
  hilfeZeile("bt roh an", "Tastenberichte roh hier zeigen (Fehlersuche)");
  hilfeZeile("seite", "Display: naechste Seite (Terminal, Info, Einst., WLAN, Stecker)");
  hilfeZeile("seite wlan", "Display: QR-Code zum WLAN, IP und Namen");
  hilfeZeile("seite stecker", "Display: Rueckseite mit allen Steckern zeigen");
  hilfeZeile("einst", "alle Einstellungen (auch auf der Display-Seite)");
  hilfeZeile("einst handshake xon", "XON/XOFF; echo an, enter crlf, lf crlf, bs bs ...");
  hilfeZeile("wifi", "WLAN einrichten: Scan, WPS, vergessen, Hotspot");
  hilfeZeile("wifi Netz Passwort", "weiteres Netz in einer Zeile (-h davor = Hauptnetz)");
  hilfeZeile("netze", "gespeicherte weitere Netze (ohne Passwoerter)");
  hilfeZeile("netzweg 2", "weiteres Netz Nr. 2 loeschen");
  hilfeZeile("coredump", "Absturzbericht vom letzten Mal zeigen");
  hilfeZeile("coredumpweg", "Absturzbericht loeschen");
  hilfeZeile("neustart", "ESP32 neu starten");
  Serial.print("\r\n");
}

void konsoleInfo() {
  embConsoleInfoAnfang(Serial, FW_VERSION, __DATE__, embGlobalRev());
  infoZeilen(zeileAus, nullptr, false);
  embMacZeile(Serial);
  embConsoleInfoEnde(Serial);
}

namespace {

// Eine Zeile von embConsolePoll(): Dialog und Menue bekommen sie ROH
// (Leerzeichen am Rand koennen zum Passwort gehoeren).
void konsolenZeile(const char *roh, size_t laenge, void *) {
  if (wifiDialog().aktiv()) {
    wifiDialog().zeile(roh);
    return;
  }
  char z[sizeof(s_puffer)];
  const size_t n = laenge < sizeof(z) - 1 ? laenge : sizeof(z) - 1;
  memcpy(z, roh, n);
  z[n] = 0;
  // Leerzeichen am Rand weg
  char *a = z;
  while (*a == ' ') ++a;
  for (char *e = a + strlen(a); e > a && e[-1] == ' ';) *--e = 0;
  if (s_wifi_menue) {
    wifiMenueZeile(a);
    return;
  }
  befehl(a);
}

// Zeile laenger als der Puffer: nicht ausfuehren, Menue/Dialog beenden
// (abbrechen(), NICHT zeile(""): leer heisst beim Passwort "offenes Netz").
void konsolenZeileZuLang(const char *, size_t, size_t hoechstens, void *) {
  s_zeile.wipe();
  Serial.printf("Zeile laenger als %u Zeichen - verworfen, nichts ausgefuehrt.\r\n", (unsigned)hoechstens);
  if (s_wifi_menue) {
    s_wifi_menue = false;
    Serial.print("WLAN-Menue abgebrochen.\r\n");
  }
  wifiDialog().abbrechen();
}

// Echo als '*', sobald ein WLAN-Passwort getippt wird
bool echoVerdecken(const char *z, size_t n, void *) {
  if (wifiDialog().aktiv()) return wifiDialog().fragtPasswort();
  if (s_wifi_menue) return false;
  size_t p = 0;
  while (p < n && z[p] == ' ') p++;
  if (n - p >= 5 && strncasecmp(z + p, "wifi ", 5) == 0)
    p += 5;
  else if (n - p >= 2 && strncasecmp(z + p, "w ", 2) == 0)
    p += 2;
  else
    return false;
  while (p < n && z[p] == ' ') p++;
  if (n - p >= 3 && strncmp(z + p, "-h ", 3) == 0) p += 3;
  const size_t ab = embWifiZeilePasswortAb(z + p, n - p);
  return ab != (size_t)-1 && n - 1 >= p + ab;
}

}  // namespace

void konsoleLoop() {
  if (s_tastatur) {
    while (Serial.available() > 0) {
      const int c = Serial.read();
      if (c < 0) return;
      if (c == STRG_KLAMMER) {
        s_tastatur = false;
        Serial.print("\r\nTastatur-Modus beendet\r\n");
        return;
      }
      // Einstellungen wie bei der BLE-Tastatur: Enter, Ruecktaste
      uint8_t b = (uint8_t)c;
      if (b == '\r' && g_einst.enter_crlf) {
        uartEingabe(reinterpret_cast<const uint8_t *>("\r\n"), 2);
        continue;
      }
      if (g_einst.bs_08 && b == 0x7F)
        b = 0x08;
      else if (!g_einst.bs_08 && b == 0x08)
        b = 0x7F;
      uartEingabe(&b, 1);
    }
    return;
  }
  embConsolePoll(Serial, s_zeile, konsolenZeile, nullptr, &Serial, konsolenZeileZuLang, echoVerdecken);
}

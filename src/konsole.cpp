#include "konsole.h"

#include <Arduino.h>

#include "anzeige.h"
#include "config.h"
#include "einstellungen.h"
#include "info.h"
#include "netz.h"
#include "uart_term.h"

namespace {

constexpr uint8_t STRG_KLAMMER = 0x1D;  // Strg-]
char s_zeile[96];
size_t s_len = 0;
char s_letztes_ende = 0;
bool s_tastatur = false;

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
  t.feed("\x1b[1mESP-VT100 Testbild\x1b[0m  (" FW_NAME " " FW_VERSION ")\r\n\r\n");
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
    netzInfo(zeileAus, nullptr, true);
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
    terminalSenden(reinterpret_cast<const uint8_t *>(arg), strlen(arg));
    terminalSenden(reinterpret_cast<const uint8_t *>("\r"), 1);
    Serial.printf("gesendet an %s: \"%s\" + CR\r\n", telnetVerbunden() ? "Telnet" : "UART", arg);
  } else if (istWort(z, "tastatur")) {
    s_tastatur = true;
    Serial.printf("Tastatur-Modus: alle Eingaben gehen an %s.\r\n"
                  "Zurueck zur Konsole mit Strg-]\r\n",
                  telnetVerbunden() ? "den Telnet-Server" : "die Terminal-Schnittstelle");
  } else if (istWort(z, "telnet")) {
    telnetBefehl(arg);
  } else if (istWort(z, "trennen")) {
    telnetTrennen();
  } else if (istWort(z, "wlan")) {
    netzInfo(zeileAus, nullptr, true);
  } else if (istWort(z, "wlan-ssid")) {
    if (strlen(arg) > 32) {
      Serial.print("SSID: hoechstens 32 Zeichen\r\n");
      return;
    }
    // Leer = kein Netz, nur eigener Zugangspunkt
    einstellungenText(g_einst.wlan_ssid, sizeof(g_einst.wlan_ssid), arg);
    einstellungenSpeichern();
    netzWlanNeu();
  } else if (istWort(z, "wlan-passwort")) {
    const size_t l = strlen(arg);
    if (l != 0 && (l < 8 || l > 64)) {
      Serial.print("Passwort: 8..63 Zeichen (64 = Hex-Schluessel), leer = offenes Netz\r\n");
      return;
    }
    einstellungenText(g_einst.wlan_pw, sizeof(g_einst.wlan_pw), arg);
    einstellungenSpeichern();
    Serial.print("WLAN-Passwort gespeichert\r\n");
    netzWlanNeu();
  } else if (istWort(z, "mitlesen")) {
    if (istWort(arg, "an") || istWort(arg, "aus")) uartMitlesen(istWort(arg, "an"));
    Serial.printf("Mitlesen: %s\r\n", uartMitlesenAktiv() ? "an" : "aus");
  } else if (istWort(z, "seite")) {
    if (istWort(arg, "terminal"))
      anzeigeSeite(Seite::TERMINAL);
    else if (istWort(arg, "info"))
      anzeigeSeite(Seite::INFO);
    else if (istWort(arg, "stecker"))
      anzeigeSeite(Seite::STECKER);
    else if (*arg == 0)
      anzeigeSeiteWeiter(+1);
    else {
      Serial.print("seite [terminal|info|stecker]\r\n");
      return;
    }
    Serial.printf("Display zeigt: %s\r\n", anzeigeSeitenName(anzeigeSeite()));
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
  hilfeZeile("senden ls -l", "Text + CR an die Terminal-Schnittstelle senden");
  hilfeZeile("tastatur", "Tastatur an die Quelle (UART/Telnet), Strg-] beendet");
  hilfeZeile("telnet 192.168.1.5 23", "Telnet-Ziel speichern und verbinden (Port: 23)");
  hilfeZeile("telnet verbinden", "zum gespeicherten Ziel verbinden");
  hilfeZeile("telnet auto an", "beim Start und nach Abbruch selbst verbinden");
  hilfeZeile("trennen", "Telnet-Verbindung beenden (UART ist wieder Quelle)");
  hilfeZeile("wlan", "WLAN-, Zugangspunkt- und Telnet-Zustand");
  hilfeZeile("wlan-ssid MeinNetz", "WLAN eintragen (leer: nur eigener Zugangspunkt)");
  hilfeZeile("wlan-passwort geheim", "WLAN-Passwort (leer: offenes Netz)");
  hilfeZeile("mitlesen an", "empfangene Bytes lesbar hier mitschreiben");
  hilfeZeile("seite", "Display: naechste Seite (Terminal, Info, Stecker)");
  hilfeZeile("seite stecker", "Display: Rueckseite mit allen Steckern zeigen");
  hilfeZeile("neustart", "ESP32 neu starten");
  Serial.print("\r\n");
}

void konsoleInfo() {
  Serial.print("\r\n------------------------------------------------------------\r\n");
  infoZeilen(zeileAus, nullptr, false);
  Serial.print("------------------------------------------------------------\r\n\r\n");
}

void konsoleLoop() {
  while (Serial.available() > 0) {
    const int c = Serial.read();
    if (c < 0) return;

    if (s_tastatur) {
      if (c == STRG_KLAMMER) {
        s_tastatur = false;
        Serial.print("\r\nTastatur-Modus beendet\r\n");
      } else {
        const uint8_t b = (uint8_t)c;
        terminalSenden(&b, 1, true);
      }
      continue;
    }

    if (c == '\r' || c == '\n') {
      // Zweite Haelfte eines CRLF/LFCR: ignorieren (am Zeichen entschieden)
      if (s_letztes_ende != 0 && s_letztes_ende != c && s_len == 0) {
        s_letztes_ende = 0;
        continue;
      }
      s_letztes_ende = (char)c;
      Serial.print("\r\n");
      s_zeile[s_len] = 0;
      befehl(s_zeile);
      s_len = 0;
      continue;
    }
    s_letztes_ende = 0;
    if (c == 0x08 || c == 0x7F) {
      if (s_len > 0) {
        s_len--;
        Serial.print("\b \b");
      }
      continue;
    }
    if (c < 0x20) continue;
    if (s_len < sizeof(s_zeile) - 1) {
      s_zeile[s_len++] = (char)c;
      Serial.write((uint8_t)c);
    }
  }
}

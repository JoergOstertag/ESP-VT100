#include "konsole.h"

#include <Arduino.h>

#include "anzeige.h"
#include "bt_tastatur.h"
#include "config.h"
#include "einstellungen.h"
#include "info.h"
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

// Testbild: geht durch denselben Parser wie die Daten vom UART.
void testbild() {
  vt::Terminal &t = g_term;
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

void befehl(char *z) {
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
      if (b < 300 || b > 2000000) {
        Serial.print("Baudrate 300..2000000 erwartet\r\n");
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
  } else if (istWort(z, "reset")) {
    g_term.reset();
    anzeigeAllesNeu(g_term);
    Serial.print("Terminal zurueckgesetzt (wie ESC c)\r\n");
  } else if (istWort(z, "test")) {
    testbild();
    Serial.print("Testbild gezeichnet\r\n");
  } else if (istWort(z, "senden")) {
    uartSenden(reinterpret_cast<const uint8_t *>(arg), strlen(arg));
    uartSenden(reinterpret_cast<const uint8_t *>("\r"), 1);
    Serial.printf("gesendet: \"%s\" + CR\r\n", arg);
  } else if (istWort(z, "tastatur")) {
    s_tastatur = true;
    Serial.print("Tastatur-Modus: alle Eingaben gehen an die Terminal-Schnittstelle.\r\n"
                 "Zurueck zur Konsole mit Strg-]\r\n");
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
  hilfeZeile("reset", "Terminal zuruecksetzen (wie ESC c)");
  hilfeZeile("test", "Testbild: Farben, Attribute, Linien, Umlaute");
  hilfeZeile("senden ls -l", "Text + CR an die Terminal-Schnittstelle senden");
  hilfeZeile("tastatur", "Tastatur an die Schnittstelle, Strg-] beendet");
  hilfeZeile("mitlesen an", "empfangene Bytes lesbar hier mitschreiben");
  hilfeZeile("bt", "BLE-Tastatur: Zustand, Zahl der Kopplungen, Belegung");
  hilfeZeile("bt koppeln", "60 s Kopplungsmodus fuer eine neue BLE-Tastatur");
  hilfeZeile("bt vergessen", "alle gekoppelten Tastaturen loeschen");
  hilfeZeile("bt layout us", "Tastenbelegung de (Vorgabe) oder us, gespeichert");
  hilfeZeile("bt roh an", "Tastenberichte roh hier zeigen (Fehlersuche)");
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
        uartSenden(&b, 1);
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

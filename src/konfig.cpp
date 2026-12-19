#include "konfig.h"

#include <Arduino.h>
#include <string.h>

#include "anzeige.h"
#include "config.h"
#include "einstellungen.h"
#include "info.h"
#include "uart_term.h"

namespace {

const uint32_t BAUDRATEN[] = {300, 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200, 230400, 460800, 921600};
const char *const FORMATE[] = {"8N1", "8N2", "8E1", "8O1", "7N1", "7E1", "7O1", "7E2"};
const uint8_t ZEILEN[] = {10, 12, 16, 20, 24, 25, 30, 32, 36, 40};
constexpr int N_BAUD = sizeof(BAUDRATEN) / sizeof(BAUDRATEN[0]);
constexpr int N_FORMAT = sizeof(FORMATE) / sizeof(FORMATE[0]);
constexpr int N_ZEILEN = sizeof(ZEILEN) / sizeof(ZEILEN[0]);

enum Id { EMULATION, BAUD, FORMAT, HANDSHAKE, ECHO, ENTER, LF, BS, UTF8, LAYOUT, ZEILEN_ID, HELL, ANZAHL };

struct Eintrag {
  const char *name;
  const char *kurz;
  const char *aus;  // Text fuer "false" bei Schaltern, nullptr = kein Schalter
  const char *an;
};
const Eintrag EINTRAEGE[ANZAHL] = {
    {"Emulation", "emulation", nullptr, nullptr},
    {"Baudrate", "baud", nullptr, nullptr},
    {"Datenformat", "format", nullptr, nullptr},
    {"Handshake", "handshake", "aus", "XON/XOFF"},
    {"Lokales Echo", "echo", "aus", "an"},
    {"Enter sendet", "enter", "CR", "CR+LF"},
    {"LF im Empfang", "lf", "nur LF", "wie CR+LF"},
    {"Ruecktaste", "bs", "DEL (7F)", "BS (08)"},
    {"Zeichensatz", "utf8", "Latin-1", "UTF-8"},
    {"Tastatur", "layout", "deutsch", "US"},
    {"Zeilen", "zeilen", nullptr, nullptr},
    {"Helligkeit", "hell", nullptr, nullptr},
};

bool *schalter(int i) {
  switch (i) {
    case HANDSHAKE: return &g_einst.xonxoff;
    case ECHO: return &g_einst.echo;
    case ENTER: return &g_einst.enter_crlf;
    case LF: return &g_einst.lf_cr;
    case BS: return &g_einst.bs_08;
    case UTF8: return &g_einst.utf8;
    case LAYOUT: return &g_einst.layout_us;
    default: return nullptr;
  }
}

int indexBaud() {
  for (int i = 0; i < N_BAUD; ++i)
    if (BAUDRATEN[i] >= g_einst.baud) return i;
  return N_BAUD - 1;
}
int indexFormat() {
  for (int i = 0; i < N_FORMAT; ++i)
    if (strcasecmp(FORMATE[i], g_einst.format) == 0) return i;
  return 0;
}
int indexZeilen() {
  for (int i = 0; i < N_ZEILEN; ++i)
    if (ZEILEN[i] >= g_einst.zeilen) return i;
  return N_ZEILEN - 1;
}
int zyklisch(int i, int n) { return ((i % n) + n) % n; }

// Wirkung der einen geaenderten Einstellung
void anwenden(int i) {
  switch (i) {
    case BAUD:
    case FORMAT:
    case HANDSHAKE:
      uartStart();
      break;
    case LF:
      g_term.lfMitCr(g_einst.lf_cr);
      break;
    case EMULATION:
      // emulation() setzt das Terminal zurueck (wie ESC c); UTF-8 und
      // LF-Verhalten sind eigene Einstellungen und bleiben
      g_term.emulation((vt::Emulation)g_einst.emulation);
      anzeigeAllesNeu(g_term);
      break;
    case UTF8:
      g_term.utf8(g_einst.utf8);
      break;
    case ZEILEN_ID:
      g_term.groesse(g_term.spalten(), g_einst.zeilen);
      anzeigeAllesNeu(g_term);
      break;
    case HELL:
      anzeigeHelligkeit(g_einst.helligkeit);
      break;
    default:
      break;  // Echo, Enter, Ruecktaste, Tastatur: werden bei jeder Taste gelesen
  }
  einstellungenSpeichern();
  char w[24];
  konfigWert(i, w, sizeof(w));
  Serial.printf("[einst] %s: %s\r\n", EINTRAEGE[i].name, w);
}

}  // namespace

int konfigAnzahl() { return ANZAHL; }
const char *konfigName(int i) { return (i >= 0 && i < ANZAHL) ? EINTRAEGE[i].name : "?"; }
const char *konfigKurz(int i) { return (i >= 0 && i < ANZAHL) ? EINTRAEGE[i].kurz : "?"; }

int konfigSuchen(const char *kurz) {
  for (int i = 0; i < ANZAHL; ++i)
    if (strcasecmp(kurz, EINTRAEGE[i].kurz) == 0) return i;
  return -1;
}

void konfigWert(int i, char *buf, size_t n) {
  if (bool *s = schalter(i)) {
    snprintf(buf, n, "%s", *s ? EINTRAEGE[i].an : EINTRAEGE[i].aus);
    return;
  }
  switch (i) {
    case EMULATION: snprintf(buf, n, "%s", vt::EMULATIONEN[g_einst.emulation].name); break;
    case BAUD: snprintf(buf, n, "%lu", (unsigned long)g_einst.baud); break;
    case FORMAT: snprintf(buf, n, "%s", g_einst.format); break;
    case ZEILEN_ID: snprintf(buf, n, "%u", (unsigned)g_einst.zeilen); break;
    case HELL: snprintf(buf, n, "%u %%", (unsigned)g_einst.helligkeit); break;
    default: snprintf(buf, n, "?"); break;
  }
}

bool konfigSchritt(int i, int richtung) {
  if (i < 0 || i >= ANZAHL) return false;
  if (bool *s = schalter(i)) {
    *s = !*s;
  } else if (i == EMULATION) {
    // In historischer Reihenfolge weiter (TTY, VT52, ADM-3A, ...)
    g_einst.emulation = (uint8_t)zyklisch(g_einst.emulation + richtung, (int)vt::Emulation::ANZAHL);
  } else if (i == BAUD) {
    g_einst.baud = BAUDRATEN[zyklisch(indexBaud() + richtung, N_BAUD)];
  } else if (i == FORMAT) {
    strcpy(g_einst.format, FORMATE[zyklisch(indexFormat() + richtung, N_FORMAT)]);
  } else if (i == ZEILEN_ID) {
    g_einst.zeilen = ZEILEN[zyklisch(indexZeilen() + richtung, N_ZEILEN)];
  } else if (i == HELL) {
    // 10..100 in Zehnern, nicht zyklisch (von 100 auf 10 waere ein Schreck)
    int h = (int)g_einst.helligkeit / 10 * 10 + richtung * 10;
    if (h < 10) h = 10;
    if (h > 100) h = 100;
    g_einst.helligkeit = (uint8_t)h;
  }
  anwenden(i);
  return true;
}

const char *konfigSetzen(int i, const char *wert) {
  if (i < 0 || i >= ANZAHL) return "unbekannte Einstellung";
  if (bool *s = schalter(i)) {
    const Eintrag &e = EINTRAEGE[i];
    bool neu;
    if (!strcasecmp(wert, "an") || !strcasecmp(wert, "ein") || !strcasecmp(wert, "1") || !strcasecmp(wert, e.an) ||
        (i == HANDSHAKE && !strcasecmp(wert, "xon")) || (i == ENTER && !strcasecmp(wert, "crlf")) ||
        (i == LF && !strcasecmp(wert, "crlf")) || (i == BS && !strcasecmp(wert, "bs")) ||
        (i == LAYOUT && !strcasecmp(wert, "us")))
      neu = true;
    else if (!strcasecmp(wert, "aus") || !strcasecmp(wert, "0") || !strcasecmp(wert, e.aus) ||
             (i == ENTER && !strcasecmp(wert, "cr")) || (i == LF && !strcasecmp(wert, "lf")) ||
             (i == BS && !strcasecmp(wert, "del")) || (i == LAYOUT && !strcasecmp(wert, "de")))
      neu = false;
    else
      return "Wert: an oder aus";
    *s = neu;
  } else if (i == EMULATION) {
    vt::Emulation e;
    if (!vt::emulationAusName(wert, e)) return "Emulation: tty vt52 adm3a hz1500 vt100";
    g_einst.emulation = (uint8_t)e;
  } else if (i == BAUD) {
    // Dieselben Grenzen wie beim Laden aus dem NVS -- sonst fiele ein hier
    // erlaubter Wert nach dem Neustart still auf die Vorgabe zurueck.
    const long b = atol(wert);
    if (b < (long)VT_BAUD_MIN || b > (long)VT_BAUD_MAX) return "Baudrate 300..2000000";
    g_einst.baud = (uint32_t)b;
  } else if (i == FORMAT) {
    if (einstellungenFormatCode(wert) == 0) return "Format: 8N1 8N2 8E1 8O1 7N1 7E1 7O1 7E2";
    for (int k = 0; k < 3; ++k) g_einst.format[k] = (char)toupper((unsigned char)wert[k]);
    g_einst.format[3] = 0;
  } else if (i == ZEILEN_ID) {
    const int z = atoi(wert);
    if (z < vt::MIN_ZEILEN || z > vt::MAX_ZEILEN) return "Zeilen 10..40";
    g_einst.zeilen = (uint8_t)z;
  } else if (i == HELL) {
    const int h = atoi(wert);
    if (h < 0 || h > 100) return "Helligkeit 0..100";
    g_einst.helligkeit = (uint8_t)h;
  }
  anwenden(i);
  return nullptr;
}

void konfigAnwenden() {
  g_term.emulation((vt::Emulation)g_einst.emulation);  // zuerst: setzt zurueck
  g_term.utf8(g_einst.utf8);
  g_term.lfMitCr(g_einst.lf_cr);
}

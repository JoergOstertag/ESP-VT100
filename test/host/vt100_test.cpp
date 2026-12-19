// Host-Test fuer das Terminalmodell (src/vt100.cpp) und die Tasten-
// uebersetzung der BLE-Tastatur (src/tasten.cpp), ohne Arduino.
// Bauen und starten: test/host/run.sh
#include <stdio.h>
#include <string.h>

#include <string>

#include "../../src/tasten.h"
#include "../../src/vt100.h"

static int fehler = 0;
static int pruefungen = 0;

#define PRUEFE(bed)                                                        \
  do {                                                                     \
    pruefungen++;                                                          \
    if (!(bed)) {                                                          \
      fehler++;                                                            \
      printf("FEHLER %s:%d: %s\n", __FILE__, __LINE__, #bed);              \
    }                                                                      \
  } while (0)

static std::string zeile(const vt::Terminal &t, int z) {
  char buf[128];
  t.zeileText(z, buf, sizeof(buf));
  return buf;
}

static std::string antworten;
static void sammle(const char *d, size_t n, void *) { antworten.append(d, n); }
static int klingeln = 0;
static void klingel(void *) { klingeln++; }

static void neu(vt::Terminal &t) {
  t.groesse(80, 24);
  t.antwortRueckruf(sammle, nullptr);
  t.klingelRueckruf(klingel, nullptr);
  antworten.clear();
}

static void test_text_und_crlf() {
  vt::Terminal t;
  neu(t);
  t.feed("Hallo\r\nWelt");
  PRUEFE(zeile(t, 0) == "Hallo");
  PRUEFE(zeile(t, 1) == "Welt");
  PRUEFE(t.cursorZeile() == 1 && t.cursorSpalte() == 4);
}

static void test_cup_und_loeschen() {
  vt::Terminal t;
  neu(t);
  t.feed("\x1b[5;10HX");
  PRUEFE(t.zelle(4, 9).glyph == 'X');
  t.feed("\x1b[2J");
  PRUEFE(zeile(t, 4) == "");
  t.feed("\x1b[H");
  PRUEFE(t.cursorZeile() == 0 && t.cursorSpalte() == 0);
  t.feed("abcdef\x1b[1;3H\x1b[K");
  PRUEFE(zeile(t, 0) == "ab");
  t.feed("\x1b[1;2H\x1b[1K");
  PRUEFE(zeile(t, 0) == "");
  // leere Parameter: CSI ;5H = Zeile 1, Spalte 5
  t.feed("\x1b[;5HQ");
  PRUEFE(t.zelle(0, 4).glyph == 'Q');
}

static void test_autowrap_letzte_spalte() {
  vt::Terminal t;
  neu(t);
  t.feed("\x1b[1;80HA");
  // Cursor bleibt auf der letzten Spalte stehen, bis das naechste Zeichen kommt
  PRUEFE(t.cursorZeile() == 0 && t.cursorSpalte() == 79);
  t.feed("B");
  PRUEFE(t.zelle(1, 0).glyph == 'B');
  // ohne Autowrap wird die letzte Spalte ueberschrieben
  t.feed("\x1b[?7l\x1b[3;80HCD");
  PRUEFE(t.zelle(2, 79).glyph == 'D');
  PRUEFE(t.zelle(3, 0).glyph == ' ');
  // CR nach dem 80. Zeichen darf keine Leerzeile erzeugen
  t.feed("\x1b[?7h\x1b[10;1H");
  for (int i = 0; i < 80; ++i) t.feed("x");
  t.feed("\r\ny");
  PRUEFE(t.zelle(10, 0).glyph == 'y');
}

static void test_rollen() {
  vt::Terminal t;
  neu(t);
  for (int i = 0; i < 30; ++i) {
    char b[16];
    snprintf(b, sizeof(b), "Z%d\r\n", i);
    t.feed(b);
  }
  // 30 Zeilen + abschliessendes CRLF: oben steht Z7, unten (Zeile 22) Z29
  PRUEFE(zeile(t, 0) == "Z7");
  PRUEFE(zeile(t, 22) == "Z29");
  PRUEFE(zeile(t, 23) == "");
}

static void test_rollbereich() {
  vt::Terminal t;
  neu(t);
  t.feed("\x1b[1;1HKopf\x1b[24;1HFuss");
  t.feed("\x1b[2;23r");  // Rollbereich 2..23, Cursor nach 1,1
  PRUEFE(t.cursorZeile() == 0);
  t.feed("\x1b[23;1H");
  t.feed("a\nb\nc\n");
  PRUEFE(zeile(t, 0) == "Kopf");
  PRUEFE(zeile(t, 23) == "Fuss");
  PRUEFE(zeile(t, 19) == "a" && zeile(t, 21) == "  c");  // LF ohne CR behaelt die Spalte
  // RI am oberen Rand rollt den Bereich nach unten
  t.feed("\x1b[2;1H\x1bM");
  PRUEFE(zeile(t, 1) == "");
  PRUEFE(zeile(t, 0) == "Kopf");
  // IL/DL
  t.feed("\x1b[r\x1b[2J\x1b[1;1H1\r\n2\r\n3\x1b[2;1H\x1b[L");
  PRUEFE(zeile(t, 1) == "" && zeile(t, 2) == "2" && zeile(t, 3) == "3");
  t.feed("\x1b[M");
  PRUEFE(zeile(t, 1) == "2");
}

static void test_sgr() {
  vt::Terminal t;
  neu(t);
  t.feed("\x1b[1;31;44mR\x1b[0mN\x1b[7mI\x1b[38;5;196mF\x1b[m");
  PRUEFE(t.zelle(0, 0).vg == 1 && t.zelle(0, 0).hg == 4 && (t.zelle(0, 0).attr & vt::A_FETT));
  PRUEFE(t.zelle(0, 1).vg == vt::FARBE_STD && t.zelle(0, 1).attr == 0);
  PRUEFE(t.zelle(0, 2).attr & vt::A_INVERS);
  PRUEFE(t.zelle(0, 3).vg == 9);  // 196 = helles Rot
  t.feed("\x1b[92mG");
  PRUEFE(t.zelle(0, 4).vg == 10);
}

static void test_dec_grafik_und_utf8() {
  vt::Terminal t;
  neu(t);
  t.feed("\x1b(0lqk\x1b(B");
  PRUEFE(t.zelle(0, 0).glyph == 0xDA && t.zelle(0, 1).glyph == 0xC4 && t.zelle(0, 2).glyph == 0xBF);
  t.feed("\x0elq\x0fl");  // SO/SI mit G1 = ASCII -> unveraendert
  PRUEFE(t.zelle(0, 3).glyph == 'l');
  t.feed("\x1b)0\x0eq\x0f");
  PRUEFE(t.zelle(0, 6).glyph == 0xC4);
  t.feed("\r\n\xc3\xa4\xc3\xb6\xc3\xbc\xc3\x9f\xe2\x94\x80\xe2\x82\xac");  // äöüß ─ €
  PRUEFE(t.zelle(1, 0).glyph == 0x84 && t.zelle(1, 1).glyph == 0x94);
  PRUEFE(t.zelle(1, 2).glyph == 0x81 && t.zelle(1, 3).glyph == 0xE1);
  PRUEFE(t.zelle(1, 4).glyph == 0xC4 && t.zelle(1, 5).glyph == 'E');
  t.utf8(false);
  t.feed("\r\n\xe4");  // Latin-1 ä
  PRUEFE(t.zelle(2, 0).glyph == 0x84);
}

static void test_antworten() {
  vt::Terminal t;
  neu(t);
  t.feed("\x1b[c");
  PRUEFE(antworten == "\x1b[?1;2c");
  antworten.clear();
  t.feed("\x1b[7;12H\x1b[6n");
  PRUEFE(antworten == "\x1b[7;12R");
  antworten.clear();
  t.feed("\x1b[5n");
  PRUEFE(antworten == "\x1b[0n");
  t.feed("\x07");
  PRUEFE(klingeln == 1);
}

static void test_osc_und_unbekanntes() {
  vt::Terminal t;
  neu(t);
  t.feed("\x1b]0;Fenstertitel\x07OK");
  PRUEFE(zeile(t, 0) == "OK");
  t.feed("\x1b]2;Titel\x1b\\!");
  PRUEFE(zeile(t, 0) == "OK!");
  const uint32_t vorher = t.statistik().unbekannt;
  t.feed("\x1b[5y");
  PRUEFE(t.statistik().unbekannt == vorher + 1);
  PRUEFE(strcmp(t.statistik().letzte_unbekannt, "ESC[5y") == 0);
}

static void test_alt_bild() {
  vt::Terminal t;
  neu(t);
  t.feed("Haupt\x1b[3;4H");
  t.feed("\x1b[?1049hVoll");
  PRUEFE(zeile(t, 0) == "");
  PRUEFE(zeile(t, 2) == "   Voll");
  t.feed("\x1b[?1049l");
  PRUEFE(zeile(t, 0) == "Haupt");
  PRUEFE(t.cursorZeile() == 2 && t.cursorSpalte() == 3);
}

static void test_tabs_und_einfuegen() {
  vt::Terminal t;
  neu(t);
  t.feed("a\tb");
  PRUEFE(t.zelle(0, 8).glyph == 'b');
  t.feed("\x1b[3g\r\tc");  // alle Tabs weg: Tab springt ans Zeilenende
  PRUEFE(t.zelle(0, 79).glyph == 'c');
  t.feed("\r\nABC\r\x1b[4hX\x1b[4l");
  PRUEFE(zeile(t, 1) == "XABC");
  t.feed("\r\x1b[2P");
  PRUEFE(zeile(t, 1) == "BC");
  t.feed("\r\x1b[2@");
  PRUEFE(zeile(t, 1) == "  BC");
}

static void test_origin_und_speichern() {
  vt::Terminal t;
  neu(t);
  t.feed("\x1b[5;10r\x1b[?6h\x1b[1;1HO");
  PRUEFE(t.zelle(4, 0).glyph == 'O');
  t.feed("\x1b[6n");
  PRUEFE(antworten == "\x1b[1;2R");
  t.feed("\x1b[?6l\x1b[r\x1b[2;2H\x1b" "7\x1b[20;20H\x1b" "8S");
  PRUEFE(t.zelle(1, 1).glyph == 'S');
}

static void test_groesse_und_reset() {
  vt::Terminal t;
  neu(t);
  t.groesse(80, 40);
  PRUEFE(t.zeilen() == 40);
  t.feed("\x1b[40;1HU");
  PRUEFE(t.zelle(39, 0).glyph == 'U');
  t.groesse(80, 99);
  PRUEFE(t.zeilen() == vt::MAX_ZEILEN);
  t.feed("abc\x1b" "c");
  PRUEFE(zeile(t, 0) == "");
}

// 0.2.1: Unterkante des Rollbereichs hinter der letzten Zeile wird wie bei
// xterm begrenzt statt die Sequenz zu verwerfen.
static void test_rollbereich_begrenzt() {
  vt::Terminal t;
  neu(t);
  t.groesse(80, 20);
  t.feed("Status\x1b[2;24r");  // Programm rechnet mit 24 Zeilen
  t.feed("\x1b[20;1HA\r\nB");  // LF in der letzten Zeile rollt nur 2..20
  PRUEFE(zeile(t, 0) == "Status");
  PRUEFE(zeile(t, 18) == "A");
  PRUEFE(zeile(t, 19) == "B");
  // Oberkante nicht vor Unterkante: weiterhin verworfen
  t.feed("\x1b[30;40r\x1b[1;1H\x1b[20;1H\n");
  PRUEFE(zeile(t, 0) == "Status");
}

// 0.2.1: CHT mit riesiger Anzahl endet am rechten Rand (und ist schnell).
static void test_cht_begrenzt() {
  vt::Terminal t;
  neu(t);
  t.feed("\x1b[999999IX");
  PRUEFE(t.zelle(0, 79).glyph == 'X');
  t.feed("\r\x1b[2IY");
  PRUEFE(t.zelle(0, 16).glyph == 'Y');
}

// 0.2.1: ungueltiges UTF-8 wird zu '?', nie zu einem Steuerzeichen-Glyph.
static void test_utf8_ungueltig() {
  vt::Terminal t;
  neu(t);
  t.feed("\xc0\x80|\xc1\xbf|\xe0\x80\x80|\xed\xa0\x80|\xf5\x80|\xf4\x90\x80\x80|");
  // C0/C1/F5 sind ungueltige Startbytes, das folgende 80/BF ein verwaistes
  // Folgebyte: je ein '?'. Ueberlang (E0 80 80), Surrogat (ED A0 80) und
  // > U+10FFFF (F4 90 80 80) sind vollstaendige, aber verbotene Folgen: ein '?'.
  PRUEFE(zeile(t, 0) == "??|??|?|?|??|?|");
  t.feed("\r\n\xc3\xa4");  // gueltiges ae bleibt
  PRUEFE(t.zelle(1, 0).glyph == 0x84);
}

// 0.2.1: SGR 38/48 in der Doppelpunkt-Form (mit und ohne Farbraum-Kennung)
static void test_sgr_doppelpunkt() {
  vt::Terminal t;
  neu(t);
  t.feed("\x1b[38:2::255:0:0mA");     // Farbraum leer
  PRUEFE(t.zelle(0, 0).vg == 9);
  t.feed("\x1b[38:2:0:0:255mB");      // ohne Farbraum
  PRUEFE(t.zelle(0, 1).vg == 12);
  t.feed("\x1b[48:5:2;1mC");          // 256er-Index, danach fett
  PRUEFE(t.zelle(0, 2).hg == 2);
  PRUEFE(t.zelle(0, 2).attr & vt::A_FETT);
  t.feed("\x1b[0;38;2;0;255;0;4mD");  // Semikolon-Form unveraendert
  PRUEFE(t.zelle(0, 3).vg == 10);
  PRUEFE(t.zelle(0, 3).attr & vt::A_UNTERSTR);
}

// 0.2.1: die letzte unbekannte Sequenz ist druckbar gemacht
static void test_unbekannt_druckbar() {
  vt::Terminal t;
  neu(t);
  t.feed("\x1b[\xc3z");  // Byte >= 0x80 in einer CSI-Sequenz
  const char *u = t.statistik().letzte_unbekannt;
  bool ok = true;
  for (const char *c = u; *c; ++c) ok = ok && *c >= 0x20 && *c < 0x7F;
  PRUEFE(ok);
  PRUEFE(strncmp(u, "ESC[?", 5) == 0);
}

// Komplett-Check: CNL/CPL halten wie CUD/CUU am Rollbereich an
static void test_cnl_cpl_rollbereich() {
  vt::Terminal t;
  neu(t);
  t.feed("\x1b[5;10r\x1b[7;5H\x1b[9E");  // im Bereich: bis Unterkante 10
  PRUEFE(t.cursorZeile() == 9 && t.cursorSpalte() == 0);
  t.feed("\x1b[7;5H\x1b[9F");             // bis Oberkante 5
  PRUEFE(t.cursorZeile() == 4 && t.cursorSpalte() == 0);
  t.feed("\x1b[12;5H\x1b[99E");           // unter dem Bereich: bis Bildrand
  PRUEFE(t.cursorZeile() == 23);
  t.feed("\x1b[2;5H\x1b[99F");            // ueber dem Bereich: bis Zeile 1
  PRUEFE(t.cursorZeile() == 0);
  t.feed("\x1b[7;5H\x1b[9A");             // CUU unveraendert
  PRUEFE(t.cursorZeile() == 4 && t.cursorSpalte() == 4);
}

// ------------------------------------------------ weitere Emulationen

static void neuEmu(vt::Terminal &t, vt::Emulation e) {
  neu(t);
  t.emulation(e);
}

static void test_emulation_namen() {
  vt::Emulation e;
  PRUEFE(vt::emulationAusName("VT52", e) && e == vt::Emulation::VT52);
  PRUEFE(vt::emulationAusName("hz1500", e) && e == vt::Emulation::HZ1500);
  PRUEFE(!vt::emulationAusName("vt5", e));
  PRUEFE(!vt::emulationAusName("vt520", e));
  // Tabelle in historischer Reihenfolge
  for (int i = 1; i < (int)vt::Emulation::ANZAHL; ++i) PRUEFE(vt::EMULATIONEN[i - 1].jahr <= vt::EMULATIONEN[i].jahr);
  vt::Terminal t;
  neu(t);
  PRUEFE(t.emulation() == vt::Emulation::VT100);  // Vorgabe
}

static void test_tty() {
  vt::Terminal t;
  neuEmu(t, vt::Emulation::TTY);
  t.feed("ab\x1b[2Jc\r\nd\te\x08X");  // ESC wird ignoriert, "[2J" erscheint
  PRUEFE(zeile(t, 0) == "ab[2Jc");
  PRUEFE(zeile(t, 1) == "d       X");  // Tab auf 8, "e", BS zurueck auf 8
  t.feed("\x07");
  PRUEFE(klingeln > 0);
  // Rollen in der letzten Zeile
  t.feed("\x1b" "c");  // wird ignoriert (kein Reset), "c" erscheint
  for (int i = 0; i < 30; ++i) t.feed("\r\n");
  t.feed("unten");
  PRUEFE(zeile(t, 23) == "unten");
  PRUEFE(t.statistik().sequenzen == 0);
}

static void test_vt52() {
  vt::Terminal t;
  neuEmu(t, vt::Emulation::VT52);
  t.feed("\x1bY%*X");  // Zeile 5 (0x25-0x20), Spalte 10 (0x2A-0x20)
  PRUEFE(t.zelle(5, 10).glyph == 'X');
  t.feed("\x1bH\x1b" "A");  // Home, hoch: bleibt (kein Rollen)
  PRUEFE(t.cursorZeile() == 0 && t.cursorSpalte() == 0);
  t.feed("\x1bY7 \x1b" "B");  // letzte Zeile (23), runter: bleibt
  PRUEFE(t.cursorZeile() == 23);
  t.feed("\x1bH\x1bI");  // oben + ESC I rollt herunter: X wandert nach Zeile 6
  PRUEFE(t.zelle(6, 10).glyph == 'X');
  // Kein Umbruch: Zeichen ab Spalte 80 ueberschreiben die letzte
  t.feed("\x1bY\" ");
  for (int i = 0; i < 85; ++i) t.feed("a");
  t.feed("Z");
  PRUEFE(t.zelle(2, 79).glyph == 'Z' && t.cursorZeile() == 2);
  PRUEFE(t.zelle(3, 0).glyph == ' ');
  // Zeile ausserhalb -> Zeile bleibt; Spalte ausserhalb -> rechter Rand
  t.feed("\x1bY#!\x1bY\x7f\x7f");
  PRUEFE(t.cursorZeile() == 3 && t.cursorSpalte() == 79);
  // Loeschen
  t.feed("\x1bY% \x1bK");
  PRUEFE(zeile(t, 5) == "");
  t.feed("\x1bH\x1bJ");
  PRUEFE(zeile(t, 2) == "" && zeile(t, 6) == "");
  // Grafik: a = Vollblock, f = Grad; nach ESC G wieder normal
  t.feed("\x1bH\x1b" "Faf\x1bGa");
  PRUEFE(t.zelle(0, 0).glyph == 0xDB && t.zelle(0, 1).glyph == 0xF8 && t.zelle(0, 2).glyph == 'a');
  // Kennung, ESC < ist beim echten VT52 unbekannt
  antworten.clear();
  t.feed("\x1bZ");
  PRUEFE(antworten == "\x1b/K");
  const uint32_t u = t.statistik().unbekannt;
  t.feed("\x1b<");
  PRUEFE(t.statistik().unbekannt == u + 1);
  // ESC Y wird durch ein neues ESC abgebrochen
  t.feed("\x1bY\x1bHq");
  PRUEFE(t.zelle(0, 0).glyph == 'q');
}

static void test_vt100_vt52_modus() {
  vt::Terminal t;
  neu(t);
  t.feed("\x1b[?2l");  // DECANM aus -> VT52-Modus
  PRUEFE(t.vt52Modus());
  t.feed("\x1bY#$V");  // Zeile 3, Spalte 4
  PRUEFE(t.zelle(3, 4).glyph == 'V');
  antworten.clear();
  t.feed("\x1bZ");
  PRUEFE(antworten == "\x1b/Z");  // VT100 im VT52-Modus
  t.feed("\x1b<");                 // zurueck nach ANSI
  PRUEFE(!t.vt52Modus());
  t.feed("\x1b[1;1HA");
  PRUEFE(t.zelle(0, 0).glyph == 'A');
  // RIS beendet den VT52-Modus ebenfalls
  t.feed("\x1b[?2l\x1b<\x1b[?2l");
  PRUEFE(t.vt52Modus());
  t.reset();
  PRUEFE(!t.vt52Modus());
}

static void test_adm3a() {
  vt::Terminal t;
  neuEmu(t, vt::Emulation::ADM3A);
  t.feed("\x1b=$(Q");  // Zeile 4, Spalte 8
  PRUEFE(t.zelle(4, 8).glyph == 'Q');
  t.feed("\x0b\x0b\x0c\x0cR");  // 2 hoch, 2 rechts (Cursor stand auf Spalte 9)
  PRUEFE(t.zelle(2, 11).glyph == 'R');
  t.feed("\x08\x08S");  // BS zweimal: Spalte 10
  PRUEFE(t.zelle(2, 10).glyph == 'S');
  t.feed("\x1eH");  // Home
  PRUEFE(t.zelle(0, 0).glyph == 'H');
  t.feed("\x0b");  // hoch in Zeile 0: bleibt
  PRUEFE(t.cursorZeile() == 0);
  // Umbruch am Zeilenende
  t.feed("\x1e");
  for (int i = 0; i < 81; ++i) t.feed("w");
  PRUEFE(t.zelle(1, 0).glyph == 'w');
  // ^Z loescht und geht nach Home
  t.feed("\x1a");
  PRUEFE(zeile(t, 0) == "" && zeile(t, 4) == "" && t.cursorZeile() == 0 && t.cursorSpalte() == 0);
  // Adresse ausserhalb wird geklemmt
  t.feed("\x1b=\x7f\x7f");
  PRUEFE(t.cursorZeile() == 23 && t.cursorSpalte() == 79);
  // Unbekannte ESC-Sequenz wird gezaehlt, VT100-Sequenzen wirken nicht
  t.feed("\x1e\x1b[2J");
  PRUEFE(t.statistik().unbekannt == 1);
  PRUEFE(zeile(t, 0) == "2J");
}

static void test_hazeltine() {
  vt::Terminal t;
  neuEmu(t, vt::Emulation::HZ1500);
  // ~ DC1 Spalte Zeile: Spalte 40 direkt (0x28), Zeile 5 als 5+96
  t.feed("~\x11\x28\x65" "A");
  PRUEFE(t.zelle(5, 40).glyph == 'A');
  // Spalte 3 als Steuerzeichen-Wert, Zeile 2 direkt: Adressbytes sind Daten
  t.feed("~\x11\x03\x02" "B");
  PRUEFE(t.zelle(2, 3).glyph == 'B');
  // Spalte 30 als 30+96 = '~': darf nicht als neue Einleitung gelten
  t.feed("~\x11~\x61" "C");
  PRUEFE(t.zelle(1, 30).glyph == 'C');
  t.feed("~\x12" "D");  // Home
  PRUEFE(t.zelle(0, 0).glyph == 'D');
  t.feed("~\x0b~\x0b\x10\x10" "E");  // 2 runter, 2 rechts (von Spalte 1)
  PRUEFE(t.zelle(2, 3).glyph == 'E');
  t.feed("~\x0c" "F");  // hoch (Cursor stand nach E auf Spalte 4)
  PRUEFE(t.zelle(1, 4).glyph == 'F');
  // Zeile einfuegen/loeschen an Zeile 1. Spalte 0 als 0+96 (0x60) -- so
  // schickt es auch echte Software, ein Nullbyte wuerde hier den String
  // beenden.
  t.feed("~\x11\x60\x01~\x1a");
  PRUEFE(zeile(t, 1) == "" && t.zelle(2, 4).glyph == 'F' && t.zelle(3, 3).glyph == 'E');
  t.feed("~\x13");
  PRUEFE(t.zelle(1, 4).glyph == 'F' && t.zelle(1, 30).glyph == 'C');
  // Bis Zeilenende ab Spalte 10: F bleibt, C (Spalte 30) geht
  t.feed("~\x11\x0a\x01~\x0f");
  PRUEFE(zeile(t, 1) == "    F");
  // Bis Bildende ab Zeile 2
  t.feed("~\x11\x60\x02~\x18");
  PRUEFE(zeile(t, 2) == "" && zeile(t, 5) == "" && zeile(t, 0) == "D" && zeile(t, 1) == "    F");
  // Halbhell (Hintergrund) und zurueck, ab Zeile 2 Spalte 0
  t.feed("~\x19h~\x1fn");
  PRUEFE((t.zelle(2, 0).attr & vt::A_HALB) && !(t.zelle(2, 1).attr & vt::A_HALB));
  // ESC als Einleitung geht ebenfalls; Bild loeschen
  t.feed("\x1b\x1c");
  PRUEFE(zeile(t, 0) == "" && t.cursorZeile() == 0);
  // Adresse 0/0 als echte Nullbytes (Laengen-Variante von feed)
  t.feed(reinterpret_cast<const uint8_t *>("~\x11\x00\x00Z"), 5);
  PRUEFE(t.zelle(0, 0).glyph == 'Z');
  t.feed("\x1b\x1c");
  // Unbekanntes wird gezaehlt und druckbar gemerkt
  t.feed("~q");
  PRUEFE(t.statistik().unbekannt == 1);
  PRUEFE(strcmp(t.statistik().letzte_unbekannt, "~ q") == 0);
  t.feed("~\x05");
  PRUEFE(strcmp(t.statistik().letzte_unbekannt, "~ ^E") == 0);
}

static void test_emulation_wechsel_setzt_zurueck() {
  vt::Terminal t;
  neu(t);
  t.feed("Hallo\x1b[1m");
  t.emulation(vt::Emulation::ADM3A);
  PRUEFE(zeile(t, 0) == "" && t.cursorZeile() == 0);
  t.feed("x");
  PRUEFE(!(t.zelle(0, 0).attr & vt::A_FETT));
  t.emulation((vt::Emulation)99);  // ungueltig -> VT100
  PRUEFE(t.emulation() == vt::Emulation::VT100);
}

// cursorSequenz() und der Parser jeder Emulation passen zusammen: jede
// Position des groessten Bildes (80x40) wird getroffen; loeschSequenz()
// leert das Bild.
static void test_cursor_sequenz_rundweg() {
  for (int e = 0; e < (int)vt::Emulation::ANZAHL; ++e) {
    vt::Terminal t;
    neu(t);
    t.groesse(80, 40);
    t.emulation((vt::Emulation)e);
    char seq[16];
    if (!vt::cursorSequenz((vt::Emulation)e, 0, 0, seq, sizeof(seq))) {
      PRUEFE(e == (int)vt::Emulation::TTY);
      PRUEFE(vt::loeschSequenz((vt::Emulation)e) == nullptr);
      continue;
    }
    bool alle = true;
    for (int z = 0; z < 40; ++z)
      for (int sp = 0; sp < 80; ++sp) {
        vt::cursorSequenz((vt::Emulation)e, z, sp, seq, sizeof(seq));
        t.feed(seq);
        alle = alle && t.cursorZeile() == z && t.cursorSpalte() == sp;
      }
    PRUEFE(alle);
    t.feed("x");
    t.feed(vt::loeschSequenz((vt::Emulation)e));
    PRUEFE(zeile(t, 39) == "" && t.cursorZeile() == 0 && t.cursorSpalte() == 0);
    PRUEFE(t.statistik().unbekannt == 0);
  }
}

static void test_tastatur_modi() {
  vt::Terminal t;
  neu(t);
  PRUEFE(!t.cursorTastenAnwendung() && !t.blockAnwendung() && !t.zeilenvorschubModus());
  t.feed("\x1b[?1h\x1b=\x1b[20h");
  PRUEFE(t.cursorTastenAnwendung() && t.blockAnwendung() && t.zeilenvorschubModus());
  t.feed("\x1b[?1l\x1b>");
  PRUEFE(!t.cursorTastenAnwendung() && !t.blockAnwendung());
  t.feed("\x1b[?1h\x1b" "c");
  PRUEFE(!t.cursorTastenAnwendung() && !t.zeilenvorschubModus());
}

// Eine Taste mit Modifier-Byte uebersetzen
static std::string tst(uint8_t usage, uint8_t mod = 0, const tasten::Optionen &o = tasten::Optionen(),
                       bool feststell = false, bool num = true) {
  char b[16];
  const size_t n = tasten::taste(usage, mod, feststell, num, o, b);
  return std::string(b, n);
}

static void test_tasten_de() {
  using namespace tasten;
  Optionen o;  // DE, UTF-8
  PRUEFE(tst(0x04) == "a");
  PRUEFE(tst(0x04, M_LSHIFT) == "A");
  PRUEFE(tst(0x1C) == "z");  // HID "Y" liegt auf deutscher Tastatur auf Z
  PRUEFE(tst(0x1D) == "y");
  PRUEFE(tst(0x1F, M_LSHIFT) == "\"");
  PRUEFE(tst(0x20, M_LSHIFT) == "\xc2\xa7");  // Paragraf
  PRUEFE(tst(0x24, M_RALT) == "{");
  PRUEFE(tst(0x14, M_RALT) == "@");          // AltGr+Q
  PRUEFE(tst(0x08, M_RALT) == "\xe2\x82\xac");  // AltGr+E = Euro
  PRUEFE(tst(0x2D) == "\xc3\x9f");          // sz
  PRUEFE(tst(0x2D, M_RALT) == "\\");
  PRUEFE(tst(0x2F) == "\xc3\xbc");          // ue
  PRUEFE(tst(0x2F, M_RSHIFT) == "\xc3\x9c");
  PRUEFE(tst(0x2F, 0, o, true) == "\xc3\x9c");  // Feststell: Ue
  PRUEFE(tst(0x30, M_RALT) == "~");
  PRUEFE(tst(0x32) == "#");
  PRUEFE(tst(0x64) == "<" && tst(0x64, M_LSHIFT) == ">" && tst(0x64, M_RALT) == "|");
  PRUEFE(tst(0x38, M_LSHIFT) == "_");
  PRUEFE(tst(0x04, 0, o, true) == "A" && tst(0x04, M_LSHIFT, o, true) == "a");
  PRUEFE(tst(0x1E, 0, o, true) == "1");  // Feststell wirkt nicht auf Ziffern
  o.utf8 = false;
  PRUEFE(tst(0x34) == "\xc3\xa4" && tst(0x34, 0, o) == "\xe4");  // ae Latin-1
  PRUEFE(tst(0x08, M_RALT, o) == "");                             // kein Euro in Latin-1
}

static void test_tasten_us() {
  using namespace tasten;
  Optionen o;
  o.layout = Layout::US;
  PRUEFE(tst(0x1C, 0, o) == "y");
  PRUEFE(tst(0x1F, M_LSHIFT, o) == "@");
  PRUEFE(tst(0x2F, 0, o) == "[");
  PRUEFE(tst(0x34, M_LSHIFT, o) == "\"");
  PRUEFE(tst(0x04, M_RALT, o) == "\x1b" "a");  // rechte Alt = Alt auf US
}

static void test_tasten_steuerung() {
  using namespace tasten;
  Optionen o;
  PRUEFE(tst(0x06, M_LSTRG) == "\x03");  // Strg-C
  PRUEFE(tst(0x07, M_RSTRG) == "\x04");  // Strg-D
  PRUEFE(tst(0x2C, M_LSTRG) == std::string(1, '\0'));
  PRUEFE(tst(0x04, M_LALT) == "\x1b" "a");
  PRUEFE(tst(0x28) == "\r");
  PRUEFE(tst(0x29) == "\x1b");
  PRUEFE(tst(0x2A) == "\x7f" && tst(0x2A, M_LSTRG) == "\x08");
  PRUEFE(tst(0x2B) == "\t" && tst(0x2B, M_LSHIFT) == "\x1b[Z");
  PRUEFE(tst(0x52) == "\x1b[A" && tst(0x50) == "\x1b[D");
  PRUEFE(tst(0x52, M_LSTRG) == "\x1b[1;5A");
  PRUEFE(tst(0x4A) == "\x1b[H" && tst(0x4D) == "\x1b[F");
  PRUEFE(tst(0x4C) == "\x1b[3~" && tst(0x4B) == "\x1b[5~" && tst(0x4E, M_LSHIFT) == "\x1b[6;2~");
  PRUEFE(tst(0x3A) == "\x1bOP" && tst(0x3D) == "\x1bOS");
  PRUEFE(tst(0x3E) == "\x1b[15~" && tst(0x45) == "\x1b[24~" && tst(0x44, M_LSHIFT) == "\x1b[23;2~");
  PRUEFE(tst(0x59) == "1" && tst(0x63) == "," && tst(0x58) == "\r");
  PRUEFE(tst(0x60, 0, o, false, false) == "\x1b[A");  // Block-8 ohne Num-Lock
  PRUEFE(tst(0x47) == "");                              // Rollen: nichts
  o.cursor_anwendung = true;
  o.block_anwendung = true;
  o.lnm = true;
  PRUEFE(tst(0x52, 0, o) == "\x1bOA");
  PRUEFE(tst(0x59, 0, o) == "\x1bOq" && tst(0x62, 0, o) == "\x1bOp" && tst(0x58, 0, o) == "\x1bOM");
  PRUEFE(tst(0x28, 0, o) == "\r\n");
  // Einstellung "Backspace sendet BS": Strg tauscht wieder
  o.backspace_bs = true;
  PRUEFE(tst(0x2A, 0, o) == "\x08" && tst(0x2A, M_LSTRG, o) == "\x7f");
}

// Einstellung "LF im Empfang = CR+LF": wirkt ohne LNM und uebersteht reset
static void test_lf_mit_cr() {
  vt::Terminal t;
  t.feed("ab\ncd");
  PRUEFE(t.cursorZeile() == 1 && t.cursorSpalte() == 4);
  t.lfMitCr(true);
  t.feed("\x1b" "c");
  PRUEFE(t.lfMitCr());
  t.feed("ab\ncd");
  PRUEFE(t.cursorZeile() == 1 && t.cursorSpalte() == 2);
  t.lfMitCr(false);
  t.feed("\n");
  PRUEFE(t.cursorSpalte() == 2);
}

static std::string gesendet;
static void sende(const char *d, size_t n, void *) { gesendet.append(d, n); }

// 0.7.0: Bewegungstasten der aelteren Emulationen
static void test_tasten_alte_emulationen() {
  using namespace tasten;
  Optionen o;
  o.pfeile = Pfeile::VT52;
  PRUEFE(tst(0x52, 0, o) == "\x1b" "A" && tst(0x50, 0, o) == "\x1b" "D" && tst(0x4A, 0, o) == "\x1bH");
  PRUEFE(tst(0x3A, 0, o) == "\x1bP" && tst(0x3D, 0, o) == "\x1bS" && tst(0x3E, 0, o) == "");
  PRUEFE(tst(0x60, 0, o, false, false) == "\x1b" "A");  // Block-8 ohne Num-Lock
  o.pfeile = Pfeile::ADM3A;
  PRUEFE(tst(0x52, 0, o) == "\x0b" && tst(0x51, 0, o) == "\x0a" && tst(0x4F, 0, o) == "\x0c" &&
         tst(0x50, 0, o) == "\x08" && tst(0x4A, 0, o) == "\x1e");
  o.pfeile = Pfeile::HZ1500;
  PRUEFE(tst(0x52, 0, o) == "~\x0c" && tst(0x51, 0, o) == "~\x0b" && tst(0x4F, 0, o) == "\x10" &&
         tst(0x4A, 0, o) == "~\x12");
  PRUEFE(tst(0x4C, 0, o) == "\x7f" && tst(0x4D, 0, o) == "" && tst(0x4B, 0, o) == "");
  o.pfeile = Pfeile::KEINE;
  PRUEFE(tst(0x52, 0, o) == "" && tst(0x3A, 0, o) == "");
  PRUEFE(tst(0x04, 0, o) == "a" && tst(0x28, 0, o) == "\r");  // Zeichen unveraendert
  // Pfeiltasten der alten Emulationen bewegen dort wirklich den Cursor
  const struct {
    vt::Emulation e;
    Pfeile p;
  } FAELLE[] = {{vt::Emulation::VT52, Pfeile::VT52}, {vt::Emulation::ADM3A, Pfeile::ADM3A},
                {vt::Emulation::HZ1500, Pfeile::HZ1500}};
  for (const auto &f : FAELLE) {
    vt::Terminal t;
    neu(t);
    t.emulation(f.e);
    t.feed("\r\n\r\n   ");  // Zeile 2, Spalte 3
    o.pfeile = f.p;
    t.feed(tst(0x52, 0, o).c_str());  // hoch
    t.feed(tst(0x50, 0, o).c_str());  // links
    PRUEFE(t.cursorZeile() == 1 && t.cursorSpalte() == 2);
    t.feed(tst(0x51, 0, o).c_str());  // runter
    t.feed(tst(0x4F, 0, o).c_str());  // rechts
    PRUEFE(t.cursorZeile() == 2 && t.cursorSpalte() == 3);
    t.feed(tst(0x4A, 0, o).c_str());  // Pos1
    PRUEFE(t.cursorZeile() == 0 && t.cursorSpalte() == 0);
  }
}

static void test_tastatur_berichte() {
  using namespace tasten;
  Optionen o;
  Tastatur k;
  gesendet.clear();
  const uint8_t a[8] = {0, 0, 0x04, 0, 0, 0, 0, 0};
  const uint8_t ab[8] = {0, 0, 0x04, 0x05, 0, 0, 0, 0};
  const uint8_t leer[8] = {0};
  k.bericht(a, 8, 1000, o, sende, nullptr);
  k.bericht(a, 8, 1010, o, sende, nullptr);  // gehalten: nichts Neues
  PRUEFE(gesendet == "a");
  k.bericht(ab, 8, 1020, o, sende, nullptr);
  PRUEFE(gesendet == "ab");
  // Wiederholung der zuletzt gedrueckten Taste (b) nach 500 ms, dann alle 33 ms
  k.takt(1500, o, sende, nullptr);
  PRUEFE(gesendet == "ab");
  k.takt(1520, o, sende, nullptr);
  PRUEFE(gesendet == "abb");
  k.takt(1552, o, sende, nullptr);
  PRUEFE(gesendet == "abb");
  k.takt(1553, o, sende, nullptr);
  PRUEFE(gesendet == "abbb");
  k.bericht(a, 8, 1560, o, sende, nullptr);  // b los: Wiederholung endet
  k.takt(3000, o, sende, nullptr);
  PRUEFE(gesendet == "abbb");
  // Ueberlauf (ErrorRollOver) aendert nichts
  const uint8_t roll[8] = {0, 0, 1, 1, 1, 1, 1, 1};
  k.bericht(roll, 8, 3010, o, sende, nullptr);
  k.bericht(leer, 8, 3020, o, sende, nullptr);
  PRUEFE(gesendet == "abbb");
  // Feststelltaste schaltet um und zaehlt fuer die LEDs
  const uint8_t caps[8] = {0, 0, 0x39, 0, 0, 0, 0, 0};
  const uint32_t z = k.ledZaehler();
  k.bericht(caps, 8, 3030, o, sende, nullptr);
  k.bericht(leer, 8, 3040, o, sende, nullptr);
  k.bericht(a, 8, 3050, o, sende, nullptr);
  PRUEFE(k.feststell() && k.ledZaehler() == z + 1 && (k.leds() & 0x02));
  PRUEFE(gesendet == "abbbA");
  k.takt(9000, o, sende, nullptr);  // lange nicht gerufen: genau eine Wiederholung
  PRUEFE(gesendet == "abbbAA");
  k.loslassen();
  k.takt(20000, o, sende, nullptr);
  PRUEFE(gesendet == "abbbAA");
  // Kurzer Bericht ohne reserviertes Feld-Ende
  Tastatur k2;
  gesendet.clear();
  const uint8_t kurz[3] = {M_LSHIFT, 0, 0x05};
  k2.bericht(kurz, 3, 0, o, sende, nullptr);
  k2.bericht(kurz, 2, 0, o, sende, nullptr);  // zu kurz: ignoriert
  PRUEFE(gesendet == "B");
}

static std::string ansicht(const vt::Terminal &t, int z) {
  char buf[128];
  t.ansichtText(z, buf, sizeof(buf));
  return buf;
}

static void test_verlauf() {
  vt::Terminal t;
  neu(t);
  // Ohne Puffer: kein Verlauf, Blaettern ohne Wirkung
  for (int i = 0; i < 30; ++i) t.feed("x\r\n");
  PRUEFE(t.verlaufZeilen() == 0);
  t.blaettern(5);
  PRUEFE(t.ansichtVersatz() == 0);

  static vt::Zelle puf[5 * vt::MAX_SPALTEN];
  t.verlaufPuffer(puf, 5);
  neu(t);
  // 24 Zeilen, Cursor unten: Zeilen 0..23 fuellen, dann 3 weitere -> 3 im Verlauf
  char b[16];
  for (int i = 0; i < 27; ++i) {
    snprintf(b, sizeof(b), "Z%d\r\n", i);
    t.feed(b);
  }
  // nach 27 Zeilen + LF steht Z27-Zeile leer unten; oben ist Z4 -> Z0..Z3 im Verlauf
  PRUEFE(t.verlaufZeilen() == 4);
  PRUEFE(zeile(t, 0) == "Z4");
  t.blaettern(2);
  PRUEFE(t.ansichtVersatz() == 2);
  PRUEFE(ansicht(t, 0) == "Z2");
  PRUEFE(ansicht(t, 1) == "Z3");
  PRUEFE(ansicht(t, 2) == "Z4");
  t.geaendertLoeschen();
  t.blaettern(100);  // begrenzt auf den Verlauf
  PRUEFE(t.ansichtVersatz() == 4);
  PRUEFE(ansicht(t, 0) == "Z0");
  PRUEFE(t.zeileGeaendert(10));  // Blaettern zeichnet alles neu
  t.blaettern(-1);
  PRUEFE(ansicht(t, 0) == "Z1");
  t.blaettern(-100);
  PRUEFE(t.ansichtVersatz() == 0);
  PRUEFE(ansicht(t, 0) == "Z4");
  // Ring voll: die aeltesten fallen heraus (Platz fuer 5)
  t.feed("Z27\r\nZ28\r\nZ29\r\n");
  PRUEFE(t.verlaufZeilen() == 5);
  t.blaettern(5);
  PRUEFE(ansicht(t, 0) == "Z2");
  PRUEFE(ansicht(t, 4) == "Z6");
  PRUEFE(ansicht(t, 5) == "Z7");
  // Empfang holt die Ansicht ans Ende
  t.feed("a");
  PRUEFE(t.ansichtVersatz() == 0);
  // Rollbereich nicht ab Zeile 0: nichts in den Verlauf
  t.verlaufLoeschen();
  t.feed("\x1b[5;20r\x1b[20;1H\n\n");
  PRUEFE(t.verlaufZeilen() == 0);
  // Alternativbild: nichts in den Verlauf
  t.feed("\x1b[r\x1b[?1049h\x1b[24;1H\n\n");
  PRUEFE(t.verlaufZeilen() == 0);
  t.feed("\x1b[?1049l\x1b[24;1H\n\n");
  PRUEFE(t.verlaufZeilen() == 2);
  // ED 3 loescht den Verlauf, ESC c nicht
  t.feed("\x1b" "c");
  PRUEFE(t.verlaufZeilen() == 2);
  t.feed("\x1b[3J");
  PRUEFE(t.verlaufZeilen() == 0);
}

static int blaettert = 0;
static void blaettern_zaehlen(int r, void *) { blaettert += r; }

static void test_blaettern_tasten() {
  using namespace tasten;
  PRUEFE(blaetterTaste(0x4B, M_LSHIFT) == 1);
  PRUEFE(blaetterTaste(0x4E, M_RSHIFT) == -1);
  PRUEFE(blaetterTaste(0x4B, 0) == 0);
  PRUEFE(blaetterTaste(0x4B, M_LSHIFT | M_LSTRG) == 0);
  PRUEFE(blaetterTaste(0x04, M_LSHIFT) == 0);
  Optionen o;
  Tastatur k;
  gesendet.clear();
  const uint8_t sbild[8] = {M_LSHIFT, 0, 0x4B, 0, 0, 0, 0, 0};
  const uint8_t leer[8] = {0};
  // Ohne Rueckruf geht die Folge an die Gegenstelle
  k.bericht(sbild, 8, 1000, o, sende, nullptr);
  PRUEFE(gesendet == "\x1b[5;2~");
  k.bericht(leer, 8, 1010, o, sende, nullptr);
  gesendet.clear();
  o.blaettern = blaettern_zaehlen;
  blaettert = 0;
  k.bericht(sbild, 8, 2000, o, sende, nullptr);
  PRUEFE(blaettert == 1);
  PRUEFE(gesendet.empty());
  k.takt(2600, o, sende, nullptr);  // Wiederholung blaettert weiter
  PRUEFE(blaettert == 2);
  PRUEFE(gesendet.empty());
}

int main() {
  test_text_und_crlf();
  test_cup_und_loeschen();
  test_autowrap_letzte_spalte();
  test_rollen();
  test_rollbereich();
  test_sgr();
  test_dec_grafik_und_utf8();
  test_antworten();
  test_osc_und_unbekanntes();
  test_alt_bild();
  test_tabs_und_einfuegen();
  test_origin_und_speichern();
  test_groesse_und_reset();
  test_rollbereich_begrenzt();
  test_cht_begrenzt();
  test_utf8_ungueltig();
  test_sgr_doppelpunkt();
  test_unbekannt_druckbar();
  test_cnl_cpl_rollbereich();
  test_emulation_namen();
  test_tty();
  test_vt52();
  test_vt100_vt52_modus();
  test_adm3a();
  test_hazeltine();
  test_emulation_wechsel_setzt_zurueck();
  test_cursor_sequenz_rundweg();
  test_tastatur_modi();
  test_tasten_de();
  test_tasten_us();
  test_tasten_steuerung();
  test_tasten_alte_emulationen();
  test_tastatur_berichte();
  test_lf_mit_cr();
  test_verlauf();
  test_blaettern_tasten();
  printf("%d Pruefungen, %d Fehler\n", pruefungen, fehler);
  return fehler == 0 ? 0 : 1;
}

// Host-Test fuer das Terminalmodell (src/vt100.cpp), ohne Arduino.
// Bauen und starten: test/host/run.sh
#include <stdio.h>
#include <string.h>

#include <string>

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
  printf("%d Pruefungen, %d Fehler\n", pruefungen, fehler);
  return fehler == 0 ? 0 : 1;
}

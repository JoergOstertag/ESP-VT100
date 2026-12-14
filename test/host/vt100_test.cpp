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
  test_tastatur_modi();
  test_tasten_de();
  test_tasten_us();
  test_tasten_steuerung();
  test_tastatur_berichte();
  test_lf_mit_cr();
  test_verlauf();
  test_blaettern_tasten();
  printf("%d Pruefungen, %d Fehler\n", pruefungen, fehler);
  return fehler == 0 ? 0 : 1;
}

// VT100/ANSI-Terminalmodell: Zeichenpuffer, Cursor und Escape-Parser.
// Arduino-frei und auf dem Rechner testbar (test/host/vt100_test.cpp); das
// Projekt liefert nur die Bytes (feed) und einen Rueckruf fuer die Antworten,
// die das Terminal an die Gegenstelle schickt (DA, DSR/CPR).
//
// Neben VT100 gibt es aeltere Emulationen (emulationen.cpp), die denselben
// Bildspeicher und dieselben Bildoperationen benutzen, aber einen eigenen,
// einfachen Parser haben -- umschaltbar mit emulation().
//
// Gespeichert wird je Zelle ein Glyph im Zeichensatz CP437 (der eingebaute
// 5x7-Font von Arduino_GFX ist CP437) -- UTF-8, Latin-1 und der
// DEC-Grafikzeichensatz werden beim Empfang dorthin uebersetzt.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace vt {

constexpr int MAX_SPALTEN = 80;
constexpr int MAX_ZEILEN = 40;
constexpr int MIN_ZEILEN = 10;

// Attribut-Bits einer Zelle
constexpr uint8_t A_FETT = 0x01;
constexpr uint8_t A_UNTERSTR = 0x02;
constexpr uint8_t A_BLINK = 0x04;
constexpr uint8_t A_INVERS = 0x08;
constexpr uint8_t A_VERSTECKT = 0x10;
constexpr uint8_t A_HALB = 0x20;

// Farbindex 0..15 (ANSI); FARBE_STD = Vorgabefarbe des Terminals.
constexpr uint8_t FARBE_STD = 0xFF;

struct Zelle {
  uint8_t glyph;  // CP437
  uint8_t vg;     // Vordergrund 0..15 oder FARBE_STD
  uint8_t hg;     // Hintergrund 0..15 oder FARBE_STD
  uint8_t attr;   // A_*
};

// Emulationen in historischer Reihenfolge (Jahr der Markteinfuehrung des
// Vorbilds). Die Zahlenwerte stehen im NVS: nur hinten anfuegen.
enum class Emulation : uint8_t {
  TTY,     // Glass-TTY / "dumb": nur druckbare Zeichen und CR LF BS HT BEL
  VT52,    // DEC VT52 (1975)
  ADM3A,   // Lear Siegler ADM-3A (1976)
  HZ1500,  // Hazeltine 1500 (ca. 1977), Einleitungszeichen '~'
  VT100,   // DEC VT100 (1978) mit ANSI-/xterm-Erweiterungen, Vorgabe
  ANZAHL
};

struct EmulationInfo {
  const char *name;   // Kurzname fuer Konsole/NVS, z.B. "vt52"
  const char *titel;  // Anzeige, z.B. "DEC VT52"
  uint16_t jahr;      // Markteinfuehrung des Vorbilds
  const char *term;   // passender TERM-Wert auf der Gegenstelle
};
// Tabelle in der Reihenfolge von Emulation (Index = Zahlenwert)
extern const EmulationInfo EMULATIONEN[(int)Emulation::ANZAHL];
// Kurzname -> Emulation; false, wenn unbekannt (Gross/klein egal)
bool emulationAusName(const char *name, Emulation &e);
// Sequenz, die in Emulation e den Cursor auf (zeile, spalte) setzt
// (0-basiert), als C-String in buf. false, wenn e keine Cursoradresse
// kennt (TTY). Fuer das Testbild und den Host-Test.
bool cursorSequenz(Emulation e, int zeile, int spalte, char *buf, size_t n);
// Sequenz "Bild loeschen und Cursor nach Home"; nullptr bei TTY.
const char *loeschSequenz(Emulation e);

// Rueckruf fuer Antworten an die Gegenstelle (z.B. "\x1b[?1;2c").
typedef void (*AntwortFn)(const char *daten, size_t laenge, void *ctx);
// Rueckruf fuer BEL (0x07).
typedef void (*KlingelFn)(void *ctx);

struct Statistik {
  uint32_t bytes;           // empfangene Bytes insgesamt
  uint32_t sequenzen;       // ausgewertete Escape-/CSI-Sequenzen
  uint32_t unbekannt;       // nicht unterstuetzte Sequenzen
  char letzte_unbekannt[24];  // die letzte davon, druckbar gemacht
};

class Terminal {
 public:
  Terminal();

  // Groesse setzen (Spalten 20..80, Zeilen 10..40) und Bildschirm loeschen.
  void groesse(int spalten, int zeilen);
  int spalten() const { return spalten_; }
  int zeilen() const { return zeilen_; }

  void antwortRueckruf(AntwortFn fn, void *ctx) { antwort_ = fn; antwort_ctx_ = ctx; }
  void klingelRueckruf(KlingelFn fn, void *ctx) { klingel_ = fn; klingel_ctx_ = ctx; }

  // UTF-8 dekodieren (Vorgabe an); aus = Bytes >= 0xA0 als Latin-1.
  void utf8(bool an) { utf8_ = an; utf8_rest_ = 0; }
  bool utf8() const { return utf8_; }

  // RIS: alles auf Anfang (Modi, Raender, Tabs, Zeichensaetze, Inhalt).
  void reset();

  // Emulation waehlen (setzt das Terminal zurueck)
  void emulation(Emulation e);
  Emulation emulation() const { return emu_; }
  // VT100 im VT52-Modus (DECANM aus, "CSI ?2l"; zurueck mit "ESC <")
  bool vt52Modus() const { return vt52_modus_; }

  void feed(uint8_t b);
  void feed(const uint8_t *p, size_t n) { for (size_t i = 0; i < n; ++i) feed(p[i]); }
  void feed(const char *s) { while (*s) feed((uint8_t)*s++); }

  const Zelle &zelle(int zeile, int spalte) const { return bild()[zeile * MAX_SPALTEN + spalte]; }

  // Cursor (0-basiert, immer innerhalb des Bildschirms)
  int cursorZeile() const { return cz_; }
  int cursorSpalte() const { return cs_; }
  bool cursorSichtbar() const { return cursor_an_; }
  // DECSCNM: ganzer Bildschirm invers
  bool bildInvers() const { return scr_invers_; }
  // Modi, die bestimmen, was die Tastatur sendet (gesetzt von der Gegenstelle)
  bool cursorTastenAnwendung() const { return cursor_anw_; }  // DECCKM
  bool blockAnwendung() const { return block_anw_; }           // DECKPAM
  bool zeilenvorschubModus() const { return lnm_; }            // LNM
  // Einstellung "LF im Empfang = CR+LF" (fuer Gegenstellen, die nur LF
  // schicken). Anders als LNM uebersteht sie reset() und ESC c.
  void lfMitCr(bool an) { lf_cr_ = an; }
  bool lfMitCr() const { return lf_cr_; }

  // Verlauf (Scrollback): Zeilen, die oben aus dem Hauptbild rollen (nur
  // bei Rollbereich ab Zeile 0, nicht im Alternativbild), landen in einem
  // Ringpuffer, den der Aufrufer stellt (auf dem Board im PSRAM). Ohne
  // Puffer gibt es keinen Verlauf. puf braucht zeilen * MAX_SPALTEN Zellen.
  void verlaufPuffer(Zelle *puf, int zeilen);
  int verlaufZeilen() const { return verlauf_anzahl_; }
  int verlaufGroesse() const { return verlauf_max_; }
  void verlaufLoeschen();
  // Ansicht: 0 = aktuelles Bild, n = um n Zeilen in den Verlauf
  // zurueckgeblaettert. blaettern(+n) geht zurueck (aelter), (-n) vor;
  // begrenzt auf 0..verlaufZeilen(). Jedes empfangene Byte stellt die
  // Ansicht wieder auf 0 (wie xterm scrollTtyOutput).
  void blaettern(int n);
  void ansichtEnde() { if (versatz_) { versatz_ = 0; allesGeaendert(); } }
  int ansichtVersatz() const { return versatz_; }
  // Zelle der ANSICHT (beachtet den Versatz); Zeile 0 = oberste sichtbare.
  const Zelle &ansichtZelle(int zeile, int spalte) const;
  // Fuer Tests: Text einer Zeile der Ansicht
  int ansichtText(int z, char *buf, int max) const;

  // Geaenderte Zeilen seit dem letzten loeschen
  bool zeileGeaendert(int z) const { return dirty_[z]; }
  void geaendertLoeschen();
  void allesGeaendert();

  const Statistik &statistik() const { return stat_; }

  // Fuer Tests: Text einer Zeile ohne Attribute (CP437, rechts gekuerzt)
  int zeileText(int z, char *buf, int max) const;

 private:
  enum class Zustand : uint8_t { GRUND, ESC, ESC_ZWISCHEN, CSI, CSI_IGNORE, STRING, STRING_ESC };
  // Zustand der einfachen Parser (emulationen.cpp)
  enum class EZ : uint8_t { GRUND, ESC, ADR_ERST, ADR_ZWEIT };

  struct Gespeichert {
    int z, s;
    uint8_t vg, hg, attr;
    bool origin, wrapnext;
    uint8_t g0, g1;
    bool gl_g1;
  };

  Zelle *bild() { return alt_aktiv_ ? alt_ : haupt_; }
  const Zelle *bild() const { return alt_aktiv_ ? alt_ : haupt_; }
  Zelle &at(int z, int s) { return bild()[z * MAX_SPALTEN + s]; }

  void zeichen(uint8_t glyph);
  // Druckbares Byte im Grundzustand: UTF-8/Latin-1 dekodieren, abbilden
  void textByte(uint8_t b);

  // Einfache Emulationen (emulationen.cpp)
  void feedEinfach(uint8_t b);
  void feedTty(uint8_t b);
  void feedVt52(uint8_t b);
  void feedAdm3a(uint8_t b);
  void feedHz1500(uint8_t b);
  void einfachUnbekannt(const char *praefix, uint8_t b);
  void cursorRechts();      // ein Schritt, bleibt am rechten Rand
  void cursorLinks();       // ein Schritt, bleibt am linken Rand
  void bildLoeschenHome();  // ganzer Bildschirm leer, Cursor oben links
  void steuerzeichen(uint8_t b);
  void escEnde(uint8_t b);
  void csiEnde(uint8_t b);
  void sgr();
  void modus(bool setzen);
  void unbekannt(uint8_t ende);

  void zeilenvorschub();
  void rueckwaerts();
  void hochRollen(int oben, int unten, int n);
  void runterRollen(int oben, int unten, int n);
  void loeschen(int z, int von, int bis);  // Spalten [von,bis)
  void loeschenZeilen(int von, int bis);   // Zeilen [von,bis)
  void cursorAuf(int z, int s);            // beachtet DECOM
  void cursorHoch(int n);                  // CUU/CPL, haelt am Rollbereich
  void cursorRunter(int n);                // CUD/VPR/CNL, ebenso
  void klemmen();
  void tabsVorgabe();
  void speichern();
  void wiederherstellen();
  void altBild(bool an, bool loeschen_dabei, bool cursor_mit);
  void antworte(const char *s);
  uint8_t uebersetzen(uint32_t cp) const;
  Zelle leer() const;
  int param(int i, int vorgabe) const;
  // Farbe aus SGR 38/48 ab Index i lesen; liefert die Zahl verbrauchter
  // Parameter nach i (beide Formen: ";5;n" / ";2;r;g;b" und ":5:n" /
  // ":2:r:g:b" / ":2:cs:r:g:b").
  int erweiterteFarbe(int i, uint8_t &farbe) const;

  Zelle haupt_[MAX_ZEILEN * MAX_SPALTEN];
  Zelle alt_[MAX_ZEILEN * MAX_SPALTEN];
  bool alt_aktiv_ = false;
  bool dirty_[MAX_ZEILEN];
  bool tabs_[MAX_SPALTEN];

  int spalten_ = 80, zeilen_ = 24;
  int cz_ = 0, cs_ = 0;
  bool wrapnext_ = false;
  int oben_ = 0, unten_ = 23;  // Rollbereich (DECSTBM), inklusiv
  uint8_t vg_ = FARBE_STD, hg_ = FARBE_STD, attr_ = 0;

  // Modi
  bool origin_ = false, autowrap_ = true, cursor_an_ = true;
  bool einfuegen_ = false, lnm_ = false, scr_invers_ = false;
  bool lf_cr_ = false;
  bool utf8_ = true;
  bool cursor_anw_ = false, block_anw_ = false;

  // Zeichensaetze: 'B' = ASCII, '0' = DEC-Grafik, 'A' = UK
  uint8_t g0_ = 'B', g1_ = 'B';
  bool gl_g1_ = false;  // SO aktiv
  uint8_t letztes_glyph_ = ' ';

  // Emulation und Zustand der einfachen Parser
  Emulation emu_ = Emulation::VT100;
  bool vt52_modus_ = false;   // VT100 mit DECANM aus
  bool vt52_grafik_ = false;  // VT52: ESC F (Grafikzeichensatz) aktiv
  EZ ez_ = EZ::GRUND;
  uint8_t ez_lead_ = 0;       // Einleitungszeichen der laufenden Sequenz
  int adr_erst_ = 0;          // erster Wert einer Cursoradresse

  Gespeichert gesp_{};
  Gespeichert gesp_haupt_{};  // fuer Modus 1049

  // Parser
  Zustand zustand_ = Zustand::GRUND;
  static constexpr int MAX_PARAM = 16;
  int params_[MAX_PARAM];
  // doppelpunkt_[i]: Parameter i folgt auf ':' (Unterparameter, z.B. die
  // Farbwerte in "38:2::r:g:b"); naechster_dp_ merkt den letzten Trenner.
  bool doppelpunkt_[MAX_PARAM];
  bool naechster_dp_ = false;
  int nparams_ = 0;
  bool param_begonnen_ = false;
  uint8_t privat_ = 0;    // '?', '>', '<', '=' oder 0
  uint8_t zwischen_ = 0;  // Zwischenzeichen 0x20..0x2F (das letzte)
  uint32_t utf8_cp_ = 0;
  uint8_t utf8_rest_ = 0;
  char seq_[24];
  uint8_t seq_len_ = 0;

  AntwortFn antwort_ = nullptr;
  void *antwort_ctx_ = nullptr;
  KlingelFn klingel_ = nullptr;
  void *klingel_ctx_ = nullptr;

  Statistik stat_{};

  void verlaufAblegen(int zeile);
  Zelle *verlauf_ = nullptr;
  int verlauf_max_ = 0;
  int verlauf_start_ = 0;   // Index der aeltesten Zeile
  int verlauf_anzahl_ = 0;
  int versatz_ = 0;
};

}  // namespace vt

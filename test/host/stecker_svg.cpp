// Schreibt die Steckerseite (src/stecker_bild.h) als SVG nach stdout --
// dieselbe Tabelle, die die Firmware zeichnet. Aufruf: test/host/run.sh
// (erzeugt doc/stecker.svg) oder von Hand:
//   g++ -DBOARD_ESP32S3_JC3248W535C -o s test/host/stecker_svg.cpp && ./s > doc/stecker.svg
// Mit --pruefen statt dessen: Texte duerfen sich weder gegenseitig noch
// Pins ueberdecken und muessen ganz im Bild liegen (Rueckgabe 1 sonst).
#include <stdio.h>
#include <string.h>

#include "../../src/stecker_bild.h"

using namespace stecker;

static void farbe(Farbe f) {
  const Rgb &c = FARBEN[f];
  printf("rgb(%d,%d,%d)", c.r, c.g, c.b);
}

// Rechteck eines Elements so, wie die Firmware es zeichnet (6x8 je Zeichen)
struct Kasten {
  int x, y, w, h;
};

static Kasten kasten(const Element &e) {
  if (e.typ == Typ::PIN) return {e.x - e.w / 2, e.y - e.h / 2, e.w, e.h};
  const int breite = 6 * (int)strlen(e.text);
  const int x = e.typ == Typ::TEXT ? e.x : (e.typ == Typ::TEXT_MITTE ? e.x - breite / 2 : e.x - breite);
  return {x, e.y, breite, 8};
}

static bool ueberlappt(const Kasten &a, const Kasten &b) {
  return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

static bool istText(const Element &e) { return e.typ != Typ::FLAECHE && e.typ != Typ::PIN; }

static int pruefen() {
  int fehler = 0, texte = 0;
  for (int i = 0; i < BILD_ANZAHL; ++i) {
    if (!istText(BILD[i])) continue;
    texte++;
    const Kasten a = kasten(BILD[i]);
    if (a.x < 0 || a.y < 0 || a.x + a.w > LCD_WIDTH || a.y + a.h > LCD_HEIGHT) {
      printf("FEHLER: \"%s\" ragt aus dem Bild\n", BILD[i].text);
      fehler++;
    }
    for (int j = 0; j < BILD_ANZAHL; ++j) {
      if (j == i || BILD[j].typ == Typ::FLAECHE) continue;
      if (istText(BILD[j]) && j < i) continue;  // Textpaare nur einmal
      if (ueberlappt(a, kasten(BILD[j]))) {
        printf("FEHLER: \"%s\" ueberdeckt %s\n", BILD[i].text, istText(BILD[j]) ? BILD[j].text : "einen Pin");
        fehler++;
      }
    }
  }
  printf("Steckerseite (RX IO%d, TX IO%d): %d Texte, %d Ueberlappungen\n", VT_UART_RX_PIN, VT_UART_TX_PIN,
         texte, fehler);
  return fehler == 0 ? 0 : 1;
}

int main(int argc, char **argv) {
  if (argc > 1 && strcmp(argv[1], "--pruefen") == 0) return pruefen();
  // 5x7-Font in 6x8-Zellen: Monospace mit 8 px Groesse kommt dem nahe.
  printf("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"960\" height=\"640\" viewBox=\"0 0 480 320\" "
         "font-family=\"monospace\" font-size=\"8.4\">\n");
  printf("<rect width=\"480\" height=\"320\" fill=\"black\"/>\n");
  for (int i = 0; i < BILD_ANZAHL; ++i) {
    const Element &e = BILD[i];
    switch (e.typ) {
      case Typ::FLAECHE:
        printf("<rect x=\"%d\" y=\"%d\" width=\"%d\" height=\"%d\" fill=\"", e.x, e.y, e.w, e.h);
        farbe(e.farbe);
        printf("\"/>\n");
        break;
      case Typ::PIN:
        printf("<rect x=\"%d\" y=\"%d\" width=\"%d\" height=\"%d\" fill=\"", e.x - e.w / 2, e.y - e.h / 2, e.w, e.h);
        farbe(e.farbe);
        printf("\"/>\n");
        break;
      case Typ::TEXT:
      case Typ::TEXT_MITTE:
      case Typ::TEXT_RECHTS: {
        // Die Firmware rechnet die Lage aus 6 px je Zeichen -- das SVG genauso,
        // damit Ueberschneidungen hier wie am Geraet auffallen.
        const int breite = 6 * (int)strlen(e.text);
        const int x = e.typ == Typ::TEXT ? e.x : (e.typ == Typ::TEXT_MITTE ? e.x - breite / 2 : e.x - breite);
        printf("<text x=\"%d\" y=\"%d\" textLength=\"%d\" fill=\"", x, e.y + 7, breite - 1);
        farbe(e.farbe);
        printf("\">%s</text>\n", e.text);
        break;
      }
    }
  }
  printf("</svg>\n");
  return 0;
}

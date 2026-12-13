// Schreibt die Steckerseite (src/stecker_bild.h) als SVG nach stdout --
// dieselbe Tabelle, die die Firmware zeichnet. Aufruf: test/host/run.sh
// (erzeugt doc/stecker.svg) oder von Hand:
//   g++ -DBOARD_ESP32S3_JC3248W535C -o s test/host/stecker_svg.cpp && ./s > doc/stecker.svg
#include <stdio.h>
#include <string.h>

#include "../../src/stecker_bild.h"

using namespace stecker;

static void farbe(Farbe f) {
  const Rgb &c = FARBEN[f];
  printf("rgb(%d,%d,%d)", c.r, c.g, c.b);
}

int main() {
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

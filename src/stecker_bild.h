// Zeichnung der Board-Rueckseite (JC3248W535C) mit allen Steckern, als
// Datentabelle. Die Firmware zeichnet sie als Wischseite (anzeige.cpp), das
// Host-Werkzeug test/host/stecker_svg.cpp macht daraus doc/stecker.svg --
// beide aus DERSELBEN Tabelle. Arduino-frei.
//
// Quelle der Lage und Beschriftung: Foto der Rueckseite
// (kangoo-display, img/board3-jc3248w535c.jpg), Siebdruck abgelesen.
// Lage in 480x320 schematisch, nicht massstaeblich; links/rechts wie auf
// dem Foto (USB-C rechts).
#pragma once

#include <stdint.h>

#include "config.h"

namespace stecker {

enum class Typ : uint8_t {
  FLAECHE,      // gefuelltes Rechteck
  PIN,          // Anschlussstift (6x6, x/y = Mitte)
  TEXT,         // Text, x/y = linke obere Ecke
  TEXT_MITTE,   // Text, x = Mitte
  TEXT_RECHTS,  // Text, x = rechtes Ende
};

enum Farbe : uint8_t {
  PLATINE,
  RAND,
  STECKER,
  METALL,
  FPC,
  STIFT,
  KOPF,
  BESCHRIFTUNG,
  GPIO,
  STROM,
  MASSE,
  GRAU,
  FARBEN_ANZAHL
};

// RGB je Farbe (Firmware rechnet in RGB565 um, das SVG nimmt sie direkt)
struct Rgb {
  uint8_t r, g, b;
};
static const Rgb FARBEN[FARBEN_ANZAHL] = {
    {10, 30, 20},     // PLATINE
    {90, 110, 100},   // RAND
    {225, 215, 185},  // STECKER (Gehaeuse)
    {150, 150, 155},  // METALL (Modul, Kartenschlitz, USB, Taster)
    {200, 120, 40},   // FPC (Display-Flachband)
    {215, 170, 60},   // STIFT
    {255, 255, 80},   // KOPF (Steckername)
    {230, 230, 230},  // BESCHRIFTUNG
    {80, 230, 255},   // GPIO
    {255, 90, 90},    // STROM
    {170, 170, 170},  // MASSE
    {140, 140, 140},  // GRAU
};

struct Element {
  Typ typ;
  int16_t x, y, w, h;
  Farbe farbe;
  const char *text;
};

#define STECKER_STR2(x) #x
#define STECKER_STR(x) STECKER_STR2(x)

// Untere Steckerreihe: Gehaeuse y 290..312, Stifte bei y 285,
// Stiftbeschriftung y 270, Steckername y 256. Stiftabstand 20 px.
#define UNTEN_PIN(x) {Typ::PIN, x, 285, 6, 6, STIFT, nullptr}
#define UNTEN_TXT(x, f, t) {Typ::TEXT_MITTE, x, 270, 0, 0, f, t}

static const Element BILD[] = {
    // Platine
    {Typ::FLAECHE, 2, 2, 476, 316, RAND, nullptr},
    {Typ::FLAECHE, 4, 4, 472, 312, PLATINE, nullptr},
    {Typ::TEXT, 8, 8, 0, 0, KOPF, "JC3248W535C Rueckseite"},
    {Typ::TEXT, 8, 20, 0, 0, BESCHRIFTUNG, "Stecker von hinten"},

    // microSD-Schlitz TF1 (Belegung in kangoo-display am Geraet ermittelt)
    {Typ::FLAECHE, 150, 6, 90, 56, METALL, nullptr},
    {Typ::TEXT, 160, 22, 0, 0, PLATINE, "TF1"},
    {Typ::TEXT, 160, 34, 0, 0, PLATINE, "microSD"},
    {Typ::TEXT, 128, 68, 0, 0, GPIO, "CS10 SCK12 MOSI11 MISO13 3V3"},

    // P5 Akku, SW1
    {Typ::FLAECHE, 296, 8, 38, 14, STECKER, nullptr},
    {Typ::PIN, 305, 15, 6, 6, STIFT, nullptr},
    {Typ::PIN, 325, 15, 6, 6, STIFT, nullptr},
    {Typ::TEXT_MITTE, 305, 26, 0, 0, MASSE, "B-"},
    {Typ::TEXT_MITTE, 325, 26, 0, 0, STROM, "B+"},
    {Typ::TEXT, 292, 38, 0, 0, KOPF, "P5 Akku"},
    {Typ::TEXT, 292, 50, 0, 0, BESCHRIFTUNG, "LiPo 1S 3,7/4,2V"},
    {Typ::FLAECHE, 352, 8, 16, 14, METALL, nullptr},
    {Typ::TEXT, 351, 26, 0, 0, BESCHRIFTUNG, "SW1"},

    // USB-C
    {Typ::FLAECHE, 446, 60, 22, 56, METALL, nullptr},
    {Typ::TEXT_RECHTS, 440, 78, 0, 0, KOPF, "USB-C"},
    {Typ::TEXT_RECHTS, 440, 90, 0, 0, BESCHRIFTUNG, "Konsole, 5 V"},

    // P1 UART -- der Terminal-Eingang
    {Typ::TEXT_RECHTS, 470, 126, 0, 0, KOPF, "P1 UART"},
    {Typ::FLAECHE, 448, 140, 24, 84, STECKER, nullptr},
    {Typ::PIN, 445, 152, 6, 6, STIFT, nullptr},
    {Typ::PIN, 445, 172, 6, 6, STIFT, nullptr},
    {Typ::PIN, 445, 192, 6, 6, STIFT, nullptr},
    {Typ::PIN, 445, 212, 6, 6, STIFT, nullptr},
    {Typ::TEXT_RECHTS, 438, 149, 0, 0, MASSE, "GND"},
    // P1 fuehrt fest U0RXD/U0TXD (GPIO44/43) -- unabhaengig davon, wo die
    // Firmware das Terminal hinlegt (vorher stand hier VT_UART_RX/TX_PIN,
    // was bei der P3-Variante falsche GPIOs an P1 gezeigt haette).
    {Typ::TEXT_RECHTS, 438, 169, 0, 0, GPIO, "RX IO44"},
    {Typ::TEXT_RECHTS, 438, 189, 0, 0, GPIO, "TX IO43"},
    {Typ::TEXT_RECHTS, 438, 209, 0, 0, STROM, "+5V"},
#if VT_UART_RX_PIN == 44 && VT_UART_TX_PIN == 43
    {Typ::TEXT_RECHTS, 472, 230, 0, 0, BESCHRIFTUNG, "Terminal"},
#else
    // Terminal liegt woanders (z.B. Umgebung jc3248w535c_p3): Pins nennen
    {Typ::TEXT_RECHTS, 472, 230, 0, 0, KOPF,
     "Terminal: RX IO" STECKER_STR(VT_UART_RX_PIN) " TX IO" STECKER_STR(VT_UART_TX_PIN)},
#endif

    // ESP32-S3-Modul und Display-Flachband
    {Typ::FLAECHE, 16, 80, 112, 108, METALL, nullptr},
    {Typ::TEXT, 24, 92, 0, 0, PLATINE, "ESP32-S3"},
    {Typ::TEXT, 24, 104, 0, 0, PLATINE, "XH-S3E N16R8"},
    {Typ::TEXT, 24, 116, 0, 0, PLATINE, "16MB Flash"},
    {Typ::TEXT, 24, 128, 0, 0, PLATINE, "8MB PSRAM"},
    {Typ::TEXT, 24, 170, 0, 0, PLATINE, "Antenne IPEX"},
    {Typ::FLAECHE, 232, 84, 96, 132, FPC, nullptr},
    {Typ::TEXT_MITTE, 280, 140, 0, 0, PLATINE, "Display"},
    {Typ::TEXT_MITTE, 280, 152, 0, 0, PLATINE, "40p FPC"},

    // Taster RST und BOOT
    {Typ::FLAECHE, 12, 206, 14, 14, METALL, nullptr},
    {Typ::FLAECHE, 42, 206, 14, 14, METALL, nullptr},
    {Typ::TEXT_MITTE, 19, 224, 0, 0, BESCHRIFTUNG, "RST"},
    {Typ::TEXT_MITTE, 49, 224, 0, 0, BESCHRIFTUNG, "BOOT"},
    {Typ::TEXT_MITTE, 49, 236, 0, 0, GPIO, "IO0"},

    // Spannungen laut Herstellerschaltplan JC3248W535 V1.0 (Bilder im Repo
    // github.com/NorthernMan54/JC3248W535EN, docs/*_schematic.jpg) und
    // ESP32-S3-Datenblatt v2.2 (VIH max = VDD + 0,3 V); nicht nachgemessen.
    {Typ::TEXT, 134, 84, 0, 0, KOPF, "Spannungen:"},
    {Typ::TEXT, 134, 96, 0, 0, GPIO, "alle IO 3,3 V"},
    {Typ::TEXT, 134, 107, 0, 0, STROM, "NICHT 5V-fest!"},
    {Typ::TEXT, 134, 118, 0, 0, BESCHRIFTUNG, "max. 3,6 V"},
    {Typ::TEXT, 134, 132, 0, 0, GPIO, "P1 RX/TX 3,3V"},
    {Typ::TEXT, 134, 143, 0, 0, BESCHRIFTUNG, " je 100R, kein"},
    {Typ::TEXT, 134, 154, 0, 0, BESCHRIFTUNG, " Pegelwandler"},
    {Typ::TEXT, 134, 168, 0, 0, STROM, "P1 +5V: Ein-"},
    {Typ::TEXT, 134, 179, 0, 0, BESCHRIFTUNG, " und Ausgang,"},
    {Typ::TEXT, 134, 190, 0, 0, BESCHRIFTUNG, " max. 5 V"},
    {Typ::TEXT, 134, 201, 0, 0, BESCHRIFTUNG, " (TVS ab 6 V)"},

    // Hinweis zu P2 (Messungen aus kangoo-display)
    {Typ::TEXT, 134, 226, 0, 0, GRAU, "IO5 misst den Akku,"},
    {Typ::TEXT, 134, 238, 0, 0, GRAU, "IO6 meldet Laden"},

    // P4 (unten links)
    {Typ::TEXT, 8, 256, 0, 0, KOPF, "P4 I2C 3,3V"},
    {Typ::FLAECHE, 8, 290, 80, 22, STECKER, nullptr},
    UNTEN_PIN(18), UNTEN_PIN(38), UNTEN_PIN(58), UNTEN_PIN(78),
    UNTEN_TXT(18, MASSE, "GND"), UNTEN_TXT(38, STROM, "3V3"),
    UNTEN_TXT(58, GPIO, "17"), UNTEN_TXT(78, GPIO, "18"),

    // P3 (gleiche Signale wie P4)
    {Typ::TEXT, 100, 256, 0, 0, KOPF, "P3 =P4"},
    {Typ::FLAECHE, 100, 290, 80, 22, STECKER, nullptr},
    UNTEN_PIN(110), UNTEN_PIN(130), UNTEN_PIN(150), UNTEN_PIN(170),
    UNTEN_TXT(110, MASSE, "GND"), UNTEN_TXT(130, STROM, "3V3"),
    UNTEN_TXT(150, GPIO, "17"), UNTEN_TXT(170, GPIO, "18"),

    // P2 (8 GPIOs)
    {Typ::TEXT, 196, 256, 0, 0, KOPF, "P2 GPIO 3,3V"},
    {Typ::FLAECHE, 196, 290, 160, 22, STECKER, nullptr},
    UNTEN_PIN(206), UNTEN_PIN(226), UNTEN_PIN(246), UNTEN_PIN(266),
    UNTEN_PIN(286), UNTEN_PIN(306), UNTEN_PIN(326), UNTEN_PIN(346),
    UNTEN_TXT(206, GPIO, "5"), UNTEN_TXT(226, GPIO, "6"), UNTEN_TXT(246, GPIO, "7"),
    UNTEN_TXT(266, GPIO, "15"), UNTEN_TXT(286, GPIO, "16"), UNTEN_TXT(306, GPIO, "46"),
    UNTEN_TXT(326, GPIO, "9"), UNTEN_TXT(346, GPIO, "14"),

    // P6 Lautsprecher
    {Typ::TEXT, 372, 256, 0, 0, KOPF, "P6 Lautspr."},
    {Typ::FLAECHE, 376, 290, 44, 22, STECKER, nullptr},
    UNTEN_PIN(388), UNTEN_PIN(408),
    UNTEN_TXT(398, BESCHRIFTUNG, "BTL 5V"),
};
static const int BILD_ANZAHL = sizeof(BILD) / sizeof(BILD[0]);

#undef UNTEN_PIN
#undef UNTEN_TXT

}  // namespace stecker

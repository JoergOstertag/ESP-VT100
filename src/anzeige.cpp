#include "anzeige.h"

#include <Arduino.h>
#include <Arduino_GFX_Library.h>
// Eigene Kopie des 5x7-Fonts (CP437, 1280 Byte) aus Arduino_GFX: die
// Bibliothek gibt ihre Tabelle nicht heraus, und das Zeichnen ueber
// drawChar() laesst zwischen Rahmenzeichen Luecken (siehe zelleZeichnen()).
#include <font/glcdfont.h>
#include <qrcode.h>

#include <emb_text.h>

#include "bt_tastatur.h"
#include "config.h"
#include "info.h"
#include "konfig.h"
#include "uart_term.h"
#include "net.h"
#include "stecker_bild.h"

namespace {

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// xterm-aehnliche 16 Farben; Blau etwas heller, damit es auf Schwarz lesbar ist.
const uint16_t PALETTE[16] = {
    rgb(0, 0, 0),       rgb(205, 0, 0),     rgb(0, 205, 0),   rgb(205, 205, 0),
    rgb(40, 80, 240),   rgb(205, 0, 205),   rgb(0, 205, 205), rgb(229, 229, 229),
    rgb(127, 127, 127), rgb(255, 60, 60),   rgb(60, 255, 60), rgb(255, 255, 60),
    rgb(100, 140, 255), rgb(255, 80, 255),  rgb(80, 255, 255), rgb(255, 255, 255),
};
constexpr uint8_t VG_STD = 7;
constexpr uint8_t HG_STD = 0;
constexpr int ZELLE_B = 6;

Arduino_DataBus *bus = new Arduino_ESP32QSPI(QSPI_CS_PIN, QSPI_SCK_PIN, QSPI_D0_PIN, QSPI_D1_PIN,
                                             QSPI_D2_PIN, QSPI_D3_PIN);
// Panel nativ 320x480 ohne Reset-Pin; IPS = false wie in kangoo-display.
Arduino_GFX *panel = new Arduino_AXS15231B(bus, GFX_NOT_DEFINED, 0, false, 320, 480);
// Framebuffer im PSRAM (~300 KB), Rotation 1 = 480x320 quer.
Arduino_Canvas *canvas = new Arduino_Canvas(320, 480, panel, 0, 0, 1);

bool s_extra[vt::MAX_ZEILEN];  // vom Cursor zusaetzlich verschmutzte Zeilen
int s_cur_z = -1, s_cur_s = -1;
bool s_cur_an = false;
uint32_t s_blink_start = 0;
uint32_t s_letzter_flush = 0;
uint32_t s_klingel_bis = 0;
bool s_klingel_gezeigt = false;
Seite s_seite = Seite::TERMINAL;
bool s_seite_gezeichnet = false;
bool s_rand_loeschen = true;
// false, wenn canvas->begin() scheiterte (kein PSRAM): dann gibt es keinen
// Framebuffer, und jedes Zeichnen schriebe ueber einen Nullzeiger.
bool s_anzeige_ok = false;

int zeilenHoehe(const vt::Terminal &t) { return LCD_HEIGHT / t.zeilen(); }
int obenRand(const vt::Terminal &t) { return (LCD_HEIGHT - zeilenHoehe(t) * t.zeilen()) / 2; }

// Direkter Zugriff auf den Framebuffer: Arduino_Canvas legt bei Rotation 1
// den logischen Punkt (x,y) an fb[x * 320 + (319 - y)] ab (writePixelPreclipped
// in Arduino_Canvas.cpp, Fassung 1.6.0). Das wird beim Start mit einem
// gezeichneten Probepunkt geprueft; stimmt es nicht, laeuft alles ueber
// drawPixel() (langsamer, aber richtig).
bool s_direkt = false;

inline void punkt(uint16_t *fb, int x, int y, uint16_t farbe) {
  if (s_direkt)
    fb[(int32_t)x * LCD_HEIGHT + (LCD_HEIGHT - 1 - y)] = farbe;
  else
    canvas->drawPixel(x, y, farbe);
}

void zelleZeichnen(const vt::Terminal &t, int z, int s, bool cursor) {
  const vt::Zelle &c = t.ansichtZelle(z, s);
  uint8_t vg = c.vg == vt::FARBE_STD ? VG_STD : c.vg;
  const uint8_t hg = c.hg == vt::FARBE_STD ? HG_STD : c.hg;
  if (c.attr & vt::A_HALB) vg = vg >= 8 ? vg - 8 : (vg == 7 ? 8 : vg);
  // Fett und Blinken werden hell dargestellt (Blinken gibt es nicht).
  if ((c.attr & (vt::A_FETT | vt::A_BLINK)) && vg < 8) vg += 8;
  uint16_t fgc = PALETTE[vg];
  uint16_t bgc = PALETTE[hg];
  const bool invers = ((c.attr & vt::A_INVERS) != 0) ^ t.bildInvers() ^ cursor;
  if (invers) {
    const uint16_t x = fgc;
    fgc = bgc;
    bgc = x;
  }
  const int zh = zeilenHoehe(t);
  const int x0 = s * ZELLE_B;
  const int y0 = obenRand(t) + z * zh;
  const uint8_t g = (c.attr & vt::A_VERSTECKT) ? ' ' : c.glyph;
  const int oben = (zh - 8) / 2;  // Leerraum ueber dem 8 px hohen Glyph
  // Rahmen- und Blockzeichen (CP437 0xB0..0xDF) reichen bis an den
  // Zellenrand, damit Linien ohne Luecken durchlaufen: die 6. Spalte
  // wiederholt die 5., die Zeilen ueber/unter dem Glyph wiederholen dessen
  // obere/untere Zeile.
  const bool rahmen = g >= 0xB0 && g <= 0xDF;
  const int unterstrich = (c.attr & vt::A_UNTERSTR) ? (zh >= 10 ? oben + 8 : zh - 1) : -1;
  uint16_t *fb = canvas->getFramebuffer();
  for (int cx = 0; cx < ZELLE_B; ++cx) {
    uint8_t spalte = 0;
    if (cx < 5)
      spalte = pgm_read_byte(&font[g * 5 + cx]);
    else if (rahmen)
      spalte = pgm_read_byte(&font[g * 5 + 4]);
    for (int ry = 0; ry < zh; ++ry) {
      bool an;
      if (ry < oben)
        an = rahmen && (spalte & 0x01);
      else if (ry >= oben + 8)
        an = rahmen && (spalte & 0x80);
      else
        an = (spalte >> (ry - oben)) & 1;
      if (ry == unterstrich) an = true;
      punkt(fb, x0 + cx, y0 + ry, an ? fgc : bgc);
    }
  }
}

// Knopf "Tastatur koppeln" auf der Info-Seite (unten rechts, unter den Zeilen)
constexpr int KNOPF_X = 300, KNOPF_Y = 250, KNOPF_B = 172, KNOPF_H = 40;

// Eine Info-Zeile ausgeben; was nicht in die Displaybreite passt
// (4 px Rand, 6 px je Zeichen = 79 Zeichen), wird eingerueckt umbrochen
// statt abgeschnitten (z.B. die Board-Zeile).
void infoZeile(const char *zeile, void *ctx) {
  int *y = static_cast<int *>(ctx);
  constexpr int ERSTE = (LCD_WIDTH - 4) / ZELLE_B;  // 79
  constexpr int FOLGE = ERSTE - 2;                  // 2 Zeichen Einzug
  size_t rest = strlen(zeile);
  int x = 4, breite = ERSTE;
  char stueck[ERSTE + 1];
  while (true) {
    const size_t n = rest < (size_t)breite ? rest : (size_t)breite;
    memcpy(stueck, zeile, n);
    stueck[n] = 0;
    canvas->setCursor(x, *y);
    canvas->print(stueck);
    *y += 10;
    zeile += n;
    rest -= n;
    if (rest == 0) break;
    x = 4 + 2 * ZELLE_B;
    breite = FOLGE;
  }
}

void infoZeichnen() {
  canvas->fillScreen(PALETTE[0]);
  canvas->setTextSize(1);
  canvas->setTextColor(PALETTE[14]);
  int y = 4;
  infoZeilen(infoZeile, &y, true);
  // Kopplungs-PIN gross, damit man ihn von der Tastatur aus lesen kann
  if (const uint32_t pin = btPasskey()) {
    char b[24];
    snprintf(b, sizeof(b), "PIN %06lu", (unsigned long)pin);
    canvas->setTextSize(4);
    canvas->setTextColor(PALETTE[11]);
    canvas->setCursor(8, KNOPF_Y);
    canvas->print(b);
    canvas->setTextSize(1);
    canvas->setCursor(8, KNOPF_Y + 36);
    canvas->print("an der Tastatur tippen, dann Enter");
  }
  const bool koppelt = btZustand() == BtZustand::KOPPELN || btZustand() == BtZustand::VERBINDET;
  canvas->fillRoundRect(KNOPF_X, KNOPF_Y, KNOPF_B, KNOPF_H, 6, koppelt ? PALETTE[3] : PALETTE[4]);
  canvas->setTextColor(PALETTE[15]);
  canvas->setCursor(KNOPF_X + 12, KNOPF_Y + 16);
  canvas->print(koppelt ? "Kopplung laeuft ..." : "Tastatur koppeln");
  canvas->setTextColor(PALETTE[11]);
  canvas->setCursor(4, LCD_HEIGHT - 12);
  canvas->print("Wischen: naechste Seite   Antippen: zurueck zum Terminal");
}

// Einstellungsseite: je Einstellung eine Zeile "Name   [<]  Wert  [>]".
// 12 Zeilen zu 24 px ab 22 enden bei 310, die Fusszeile steht bei 311.
constexpr int EINST_Y0 = 22, EINST_H = 24, EINST_X_LINKS = 236, EINST_X_RECHTS = 426, EINST_KNOPF_B = 48;
constexpr int EINST_X_TEILUNG = 292;  // links davon (ab 228) = zurueck, rechts = vor

void einstZeichnen() {
  canvas->fillScreen(PALETTE[0]);
  canvas->setTextSize(1);
  canvas->setTextColor(PALETTE[14]);
  canvas->setCursor(4, 6);
  canvas->print("Einstellungen   " FW_NAME " Ver: " FW_VERSION " (" __DATE__ ")");
  if (uartAngehalten()) {
    canvas->setTextColor(PALETTE[11]);
    canvas->setCursor(330, 6);
    canvas->print("Gegenstelle: XOFF");
  }
  char w[24];
  for (int i = 0; i < konfigAnzahl(); ++i) {
    const int y = EINST_Y0 + i * EINST_H;
    if (i % 2 == 0) canvas->fillRect(0, y, LCD_WIDTH, EINST_H, rgb(24, 24, 32));
    canvas->setTextSize(2);
    canvas->setTextColor(PALETTE[7]);
    canvas->setCursor(6, y + 4);
    canvas->print(konfigName(i));
    canvas->fillRoundRect(EINST_X_LINKS, y + 2, EINST_KNOPF_B, EINST_H - 4, 4, PALETTE[4]);
    canvas->fillRoundRect(EINST_X_RECHTS, y + 2, EINST_KNOPF_B, EINST_H - 4, 4, PALETTE[4]);
    canvas->setTextColor(PALETTE[15]);
    canvas->setCursor(EINST_X_LINKS + 18, y + 4);
    canvas->print("<");
    canvas->setCursor(EINST_X_RECHTS + 18, y + 4);
    canvas->print(">");
    konfigWert(i, w, sizeof(w));
    const int breite = 12 * (int)strlen(w);
    const int mitte = (EINST_X_LINKS + EINST_KNOPF_B + EINST_X_RECHTS) / 2;
    canvas->setTextColor(PALETTE[11]);
    canvas->setCursor(mitte - breite / 2, y + 4);
    canvas->print(w);
  }
  canvas->setTextSize(1);
  canvas->setTextColor(PALETTE[8]);
  canvas->setCursor(4, LCD_HEIGHT - 9);
  canvas->print("< > tippen aendert (sofort gespeichert)   Wischen: naechste Seite");
}

// WLAN-Seite: QR-Code zum Verbinden mit dem Netz, in dem das Geraet gerade
// ist (oder mit seinem Hotspot), daneben Name, IP und Adressen. Heller
// Grund, weil Handykameras einen QR-Code auf Schwarz schlecht lesen.
// Version 7 (45x45 Module) traegt bei ECC_LOW 154 Byte - genug fuer SSID
// mit 32 und Passwort mit 63 Zeichen samt Maskierung.
constexpr uint8_t QR_VERSION = 7;
String s_wlan_stand;  // was zuletzt gezeichnet wurde

String wlanStand() { return netSsid() + "|" + netIp() + "|" + netDnsStatus() + "|" + String(netIstHotspot()); }

void wlanZeichnen() {
  s_wlan_stand = wlanStand();
  const uint16_t WEISS = PALETTE[15], SCHWARZ = PALETTE[0];
  canvas->fillScreen(WEISS);
  canvas->setTextColor(SCHWARZ);
  canvas->setTextSize(1);
  canvas->setCursor(8, 6);
  canvas->print(FW_NAME " Ver: " FW_VERSION " (" __DATE__ ")");
  const String ssid = netSsid();
  const int textX = 300;
  if (ssid.isEmpty()) {
    canvas->setTextSize(2);
    canvas->setCursor(10, 60);
    canvas->print("Kein WLAN aktiv");
    canvas->setTextSize(1);
    canvas->setCursor(10, 100);
    canvas->print(netIstEingerichtet() ? "Verbindungsaufbau laeuft; ohne Erfolg kommt nach" : "Nichts eingerichtet.");
    canvas->setCursor(10, 112);
    canvas->print(netIstEingerichtet() ? "einer Minute der eigene Hotspot." : "USB-Konsole: \"wifi\"");
  } else {
    const String pw = netQrPasswort();
    const std::string text = embtext::wifiQrText(ssid.c_str(), pw.c_str());
    QRCode qr;
    uint8_t puffer[qrcode_getBufferSize(QR_VERSION)];
    if (qrcode_initText(&qr, puffer, QR_VERSION, ECC_LOW, text.c_str()) == 0) {
      const int m = 6, x0 = 10, y0 = 22;
      for (uint8_t qy = 0; qy < qr.size; qy++)
        for (uint8_t qx = 0; qx < qr.size; qx++)
          if (qrcode_getModule(&qr, qx, qy)) canvas->fillRect(x0 + qx * m, y0 + qy * m, m, m, SCHWARZ);
    } else {
      canvas->setCursor(10, 60);
      canvas->print("QR-Code fehlgeschlagen");
    }
    int y = 30;
    auto zeile = [&](const char *t, uint8_t groesse) {
      canvas->setTextSize(groesse);
      canvas->setCursor(textX, y);
      canvas->print(t);
      y += 8 * groesse + 6;
    };
    zeile(netIstHotspot() ? "Eigener Hotspot:" : "Verbunden mit:", 1);
    String kurz = ssid.length() > 14 ? ssid.substring(0, 13) + "~" : ssid;
    zeile(kurz.c_str(), 2);
    y += 6;
    zeile("IP:", 1);
    zeile(netIp().c_str(), 1);
    y += 6;
    zeile("Name (mDNS):", 1);
    zeile(netHostname().c_str(), 1);
    y += 6;
    zeile("Name (DNS):", 1);
    String dns = netDnsStatus();
    if (dns.length() > 28) dns = dns.substring(0, 27) + "~";
    zeile(dns.c_str(), 1);
    y += 10;
    zeile("QR-Code scannen", 1);
    zeile("zum Verbinden", 1);
    y += 6;
    zeile(("Web: http://" + netIp()).c_str(), 1);
  }
  canvas->setTextColor(PALETTE[8]);
  canvas->setCursor(8, LCD_HEIGHT - 12);
  canvas->print("Wischen: naechste Seite   Antippen: zurueck zum Terminal");
}

// Board-Rueckseite mit allen Steckern aus stecker_bild.h
void steckerZeichnen() {
  using namespace stecker;
  auto farbe = [](Farbe f) { return rgb(FARBEN[f].r, FARBEN[f].g, FARBEN[f].b); };
  canvas->fillScreen(PALETTE[0]);
  canvas->setTextSize(1);
  for (int i = 0; i < BILD_ANZAHL; ++i) {
    const Element &e = BILD[i];
    switch (e.typ) {
      case Typ::FLAECHE:
        canvas->fillRect(e.x, e.y, e.w, e.h, farbe(e.farbe));
        break;
      case Typ::PIN:
        canvas->fillRect(e.x - e.w / 2, e.y - e.h / 2, e.w, e.h, farbe(e.farbe));
        break;
      case Typ::TEXT:
      case Typ::TEXT_MITTE:
      case Typ::TEXT_RECHTS: {
        const int breite = 6 * (int)strlen(e.text);
        const int x = e.typ == Typ::TEXT ? e.x : (e.typ == Typ::TEXT_MITTE ? e.x - breite / 2 : e.x - breite);
        canvas->setTextColor(farbe(e.farbe));
        canvas->setCursor(x, e.y);
        canvas->print(e.text);
        break;
      }
    }
  }
  // Firmware-Stand (Regel: jede Info-Anzeige nennt ihn)
  canvas->setTextColor(farbe(GRAU));
  canvas->setCursor(8, 32);
  canvas->print("Ver: " FW_VERSION " (" __DATE__ ")");
}

}  // namespace

void anzeigeHelligkeit(uint8_t prozent) {
  if (prozent > 100) prozent = 100;
  const uint32_t max = (1u << BL_PWM_BITS) - 1u;
  ledcWrite(BL_PWM_KANAL, (uint32_t)prozent * max / 100u);
}

void anzeigeInit(uint8_t helligkeit_prozent) {
  ledcSetup(BL_PWM_KANAL, BL_PWM_HZ, BL_PWM_BITS);
  ledcAttachPin(LCD_BL_PIN, BL_PWM_KANAL);
  anzeigeHelligkeit(helligkeit_prozent);
  if (!canvas->begin() || canvas->getFramebuffer() == nullptr) {
    Serial.println("[anzeige] canvas->begin() fehlgeschlagen (PSRAM?) -- Display bleibt aus");
    s_anzeige_ok = false;
    return;
  }
  s_anzeige_ok = true;
  canvas->fillScreen(PALETTE[0]);
  canvas->setTextWrap(false);
  canvas->setTextSize(1);
  // Probepunkt fuer den direkten Framebuffer-Zugriff (siehe punkt())
  uint16_t *fb = canvas->getFramebuffer();
  canvas->drawPixel(3, 5, 0xFFFF);
  s_direkt = fb[3 * LCD_HEIGHT + (LCD_HEIGHT - 1 - 5)] == 0xFFFF;
  canvas->drawPixel(3, 5, PALETTE[0]);
  Serial.printf("[anzeige] Framebuffer %s\r\n",
                s_direkt ? "direkt beschrieben" : "ueber drawPixel() (Lage weicht ab)");
  canvas->flush();
}

void anzeigeAllesNeu(vt::Terminal &t) {
  s_rand_loeschen = true;
  t.allesGeaendert();
}

void anzeigeKlingel() { s_klingel_bis = millis() + VT_KLINGEL_MS; }

void anzeigeSeite(Seite s) {
  if (s >= Seite::ANZAHL) s = Seite::TERMINAL;
  s_seite = s;
  s_seite_gezeichnet = false;
  if (s == Seite::TERMINAL) s_rand_loeschen = true;
}

Seite anzeigeSeite() { return s_seite; }

bool anzeigeKoppelnKnopf(int16_t x, int16_t y) {
  // 8 px Zugabe ringsum: der Finger trifft ungenauer als der Rand
  return s_seite == Seite::INFO && x >= KNOPF_X - 8 && x < KNOPF_X + KNOPF_B + 8 && y >= KNOPF_Y - 8 &&
         y < KNOPF_Y + KNOPF_H + 8;
}

void anzeigeSeiteWeiter(int schritt) {
  const int n = (int)Seite::ANZAHL;
  anzeigeSeite((Seite)((((int)s_seite + schritt) % n + n) % n));
}

const char *anzeigeSeitenName(Seite s) {
  switch (s) {
    case Seite::TERMINAL:
      return "Terminal";
    case Seite::INFO:
      return "Info";
    case Seite::EINST:
      return "Einstellungen";
    case Seite::WLAN:
      return "WLAN (QR-Code)";
    case Seite::STECKER:
      return "Stecker (Rueckseite)";
    default:
      return "?";
  }
}

void anzeigeZeichnen(vt::Terminal &t) {
  if (!s_anzeige_ok) {
    t.geaendertLoeschen();  // nichts zu zeichnen; Terminal laeuft weiter
    return;
  }
  const uint32_t jetzt = millis();
  if (jetzt - s_letzter_flush < VT_FLUSH_MS) return;

  if (s_seite == Seite::INFO) {
    // Die Info-Seite einmal je Sekunde auffrischen (Zaehler, USB-Zustand).
    if (!s_seite_gezeichnet || jetzt - s_letzter_flush >= 1000) {
      infoZeichnen();
      canvas->flush();
      s_letzter_flush = jetzt;
      s_seite_gezeichnet = true;
    }
    return;
  }
  if (s_seite == Seite::EINST) {
    // Neu zeichnen nach jeder Aenderung (anzeigeEinstTipp setzt
    // s_seite_gezeichnet zurueck) und einmal je Sekunde (XOFF-Anzeige,
    // Aenderungen ueber Konsole oder Web).
    if (!s_seite_gezeichnet || jetzt - s_letzter_flush >= 1000) {
      einstZeichnen();
      canvas->flush();
      s_letzter_flush = jetzt;
      s_seite_gezeichnet = true;
    }
    return;
  }
  if (s_seite == Seite::WLAN) {
    // Neu zeichnen nur, wenn sich Netz, IP oder Name geaendert haben
    // (QR-Code und weisse Flaeche kosten einen vollen Flush).
    static uint32_t pruef = 0;
    if (!s_seite_gezeichnet || (jetzt - pruef >= 2000 && wlanStand() != s_wlan_stand)) {
      wlanZeichnen();
      canvas->flush();
      s_letzter_flush = jetzt;
      s_seite_gezeichnet = true;
    }
    if (jetzt - pruef >= 2000) pruef = jetzt;
    return;
  }
  if (s_seite == Seite::STECKER) {
    if (!s_seite_gezeichnet) {
      steckerZeichnen();
      canvas->flush();
      s_letzter_flush = jetzt;
      s_seite_gezeichnet = true;
    }
    return;
  }

  bool etwas = false;
  if (s_rand_loeschen) {
    canvas->fillScreen(PALETTE[t.bildInvers() ? VG_STD : HG_STD]);
    t.allesGeaendert();
    s_rand_loeschen = false;
    etwas = true;
  }

  // Cursor: bei jeder Bewegung sichtbar neu anfangen zu blinken.
  const int cz = t.cursorZeile(), cs = t.cursorSpalte();
  if (cz != s_cur_z || cs != s_cur_s) s_blink_start = jetzt;
  const bool phase = ((jetzt - s_blink_start) / VT_CURSOR_BLINK_MS) % 2 == 0;
  // Im Verlauf kein Cursor: seine Zeile ist dann woanders oder gar nicht zu sehen.
  const bool cur_an = t.cursorSichtbar() && phase && t.ansichtVersatz() == 0;
  if (cz != s_cur_z || cs != s_cur_s || cur_an != s_cur_an) {
    if (s_cur_z >= 0 && s_cur_z < t.zeilen()) s_extra[s_cur_z] = true;
    s_extra[cz] = true;
  }

  for (int z = 0; z < t.zeilen(); ++z) {
    if (!t.zeileGeaendert(z) && !s_extra[z]) continue;
    for (int s = 0; s < t.spalten(); ++s) zelleZeichnen(t, z, s, cur_an && z == cz && s == cs);
    s_extra[z] = false;
    etwas = true;
  }
  t.geaendertLoeschen();
  // Im Verlauf oben rechts anzeigen, wie weit zurueck (wird mit Zeile 0
  // neu gezeichnet, und die wird bei jedem Blaettern neu gezeichnet).
  if (etwas && t.ansichtVersatz() > 0) {
    char b[32];
    snprintf(b, sizeof(b), " Verlauf -%d/%d ", t.ansichtVersatz(), t.verlaufZeilen());
    const int breite = (int)strlen(b) * ZELLE_B;
    const int y = obenRand(t);  // nicht in den Rand: der wird beim Zurueckkehren nicht neu gezeichnet
    canvas->fillRect(LCD_WIDTH - breite, y, breite, 8, PALETTE[11]);
    canvas->setTextSize(1);
    canvas->setTextColor(PALETTE[0]);
    canvas->setCursor(LCD_WIDTH - breite, y);
    canvas->print(b);
  }
  s_cur_z = cz;
  s_cur_s = cs;
  s_cur_an = cur_an;

  // Sichtbare Klingel: gelber Rahmen, danach alles neu
  const bool klingel = (int32_t)(s_klingel_bis - jetzt) > 0;
  if (klingel && !s_klingel_gezeigt) {
    canvas->drawRect(0, 0, LCD_WIDTH, LCD_HEIGHT, PALETTE[11]);
    canvas->drawRect(1, 1, LCD_WIDTH - 2, LCD_HEIGHT - 2, PALETTE[11]);
    s_klingel_gezeigt = true;
    etwas = true;
  } else if (!klingel && s_klingel_gezeigt) {
    s_klingel_gezeigt = false;
    s_rand_loeschen = true;  // Rahmen liegt teils im Rand, teils in Zellen
  }

  if (etwas) {
    canvas->flush();
    s_letzter_flush = jetzt;
  }
}

bool anzeigeEinstTipp(int16_t x, int16_t y) {
  if (s_seite != Seite::EINST) return false;
  const int zeile = (y - EINST_Y0) / EINST_H;
  if (y < EINST_Y0 || zeile >= konfigAnzahl() || x < EINST_X_LINKS - 8) return true;
  konfigSchritt(zeile, x < EINST_X_TEILUNG ? -1 : +1);
  s_seite_gezeichnet = false;
  return true;
}

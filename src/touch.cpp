// Touch-Abfrage nach dem Verfahren aus kangoo-display (keypad_touch_axs15231.cpp,
// dort am selben Board im Betrieb): 11-Byte-Lesekommando an 0x3B, Antwort
// 8 Byte; Rohkoordinaten beziehen sich auf das 320x480-Hochformat und werden
// wie dort fuer die Querlage umgerechnet (x = raw_y, y = 320 - raw_x).
#include "touch.h"

#include <Arduino.h>
#include <Wire.h>

#include "config.h"

namespace {

constexpr uint8_t AXS_TOUCH_ADDR = 0x3B;
constexpr uint8_t AXS_READ_TOUCHPAD[11] = {0xb5, 0xab, 0xa5, 0x5a, 0x0, 0x0, 0x0, 0x8};

// Gleiche Schwellen wie kangoo-display
constexpr uint32_t WISCH_MAX_MS = 700;
constexpr int16_t WISCH_MIN_DX = 60;  // auch fuer senkrechtes Wischen
constexpr int16_t TIPP_MAX_WEG = 20;

bool s_beruehrt = false;
bool s_taste = false;
int16_t s_start_x = 0, s_start_y = 0, s_letzt_x = 0, s_letzt_y = 0;
uint32_t s_start_ms = 0;
uint32_t s_letzte_abfrage = 0;

bool lesen(int16_t &x, int16_t &y) {
  Wire.beginTransmission(AXS_TOUCH_ADDR);
  Wire.write(AXS_READ_TOUCHPAD, sizeof(AXS_READ_TOUCHPAD));
  if (Wire.endTransmission() != 0) return false;
  delayMicroseconds(50);
  Wire.requestFrom(AXS_TOUCH_ADDR, (uint8_t)8);
  uint8_t d[8] = {0};
  int i = 0;
  while (Wire.available() && i < 8) d[i++] = Wire.read();
  if (i < 8) return false;
  if (d[0] != 0 || d[1] == 0) return false;
  const uint16_t raw_x = ((d[2] & 0x0F) << 8) | d[3];
  const uint16_t raw_y = ((d[4] & 0x0F) << 8) | d[5];
  x = (int16_t)raw_y;
  y = (int16_t)(LCD_HEIGHT - (int16_t)raw_x);
  return true;
}

}  // namespace

void touchInit() {
  Wire.begin(TOUCH_SDA_PIN, TOUCH_SCL_PIN);
  Wire.beginTransmission(AXS_TOUCH_ADDR);
  const uint8_t err = Wire.endTransmission();
  Serial.printf("[touch] AXS15231B (I2C 0x%02X): %s\r\n", AXS_TOUCH_ADDR,
                err == 0 ? "antwortet" : "KEINE Antwort");
  pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);
}

void touchTippOrt(int16_t &x, int16_t &y) {
  x = s_start_x;
  y = s_start_y;
}

TouchEreignis touchEreignis() {
  const uint32_t jetzt = millis();
  if (jetzt - s_letzte_abfrage < TOUCH_POLL_MS) return TouchEreignis::NICHTS;
  s_letzte_abfrage = jetzt;

  TouchEreignis e = TouchEreignis::NICHTS;
  int16_t x = 0, y = 0;
  const bool t = lesen(x, y);
  if (t) {
    if (!s_beruehrt) {
      s_start_x = x;
      s_start_y = y;
      s_start_ms = jetzt;
    }
    s_letzt_x = x;
    s_letzt_y = y;
  } else if (s_beruehrt) {
    // Losgelassen: Weg und Dauer entscheiden
    const int16_t dx = s_letzt_x - s_start_x;
    const int16_t dy = s_letzt_y - s_start_y;
    const int16_t adx = dx < 0 ? -dx : dx;
    const int16_t ady = dy < 0 ? -dy : dy;
    if (jetzt - s_start_ms <= WISCH_MAX_MS && adx >= WISCH_MIN_DX && adx > ady)
      e = dx < 0 ? TouchEreignis::WISCH_LINKS : TouchEreignis::WISCH_RECHTS;
    else if (jetzt - s_start_ms <= WISCH_MAX_MS && ady >= WISCH_MIN_DX && ady > adx)
      e = dy < 0 ? TouchEreignis::WISCH_HOCH : TouchEreignis::WISCH_RUNTER;
    else if (adx <= TIPP_MAX_WEG && ady <= TIPP_MAX_WEG)
      e = TouchEreignis::TIPPEN;
  }
  s_beruehrt = t;

  const bool taste = digitalRead(BOOT_BUTTON_PIN) == LOW;
  if (taste && !s_taste) e = TouchEreignis::TASTE;
  s_taste = taste;
  return e;
}

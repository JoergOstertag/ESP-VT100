// Touch-Abfrage nach dem Verfahren aus kangoo-display (keypad_touch_axs15231.cpp,
// dort am selben Board im Betrieb): 11-Byte-Lesekommando an 0x3B, Antwort 8 Byte.
#include "touch.h"

#include <Arduino.h>
#include <Wire.h>

#include "config.h"

namespace {

constexpr uint8_t AXS_TOUCH_ADDR = 0x3B;
constexpr uint8_t AXS_READ_TOUCHPAD[11] = {0xb5, 0xab, 0xa5, 0x5a, 0x0, 0x0, 0x0, 0x8};

bool s_beruehrt = false;
bool s_taste = false;
uint32_t s_letzte_abfrage = 0;

bool beruehrt() {
  Wire.beginTransmission(AXS_TOUCH_ADDR);
  Wire.write(AXS_READ_TOUCHPAD, sizeof(AXS_READ_TOUCHPAD));
  if (Wire.endTransmission() != 0) return false;
  delayMicroseconds(50);
  Wire.requestFrom(AXS_TOUCH_ADDR, (uint8_t)8);
  uint8_t d[8] = {0};
  int i = 0;
  while (Wire.available() && i < 8) d[i++] = Wire.read();
  if (i < 8) return false;
  return d[0] == 0 && d[1] != 0;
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

bool touchAngetippt() {
  const uint32_t jetzt = millis();
  if (jetzt - s_letzte_abfrage < TOUCH_POLL_MS) return false;
  s_letzte_abfrage = jetzt;

  bool ereignis = false;
  // Ausloesen beim Loslassen, damit ein Finger, der liegen bleibt, nur
  // einmal zaehlt.
  const bool t = beruehrt();
  if (!t && s_beruehrt) ereignis = true;
  s_beruehrt = t;

  const bool taste = digitalRead(BOOT_BUTTON_PIN) == LOW;
  if (taste && !s_taste) ereignis = true;
  s_taste = taste;
  return ereignis;
}

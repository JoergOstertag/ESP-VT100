#include "einstellungen.h"

#include <Arduino.h>
#include <Preferences.h>
#include <string.h>

#include "config.h"
#include "vt100.h"

Einstellungen g_einst = {VT_BAUD_VORGABE, "8N1", VT_ZEILEN_VORGABE, true, BL_VORGABE_PROZENT,
                         (uint8_t)vt::Emulation::VT100};

uint32_t einstellungenFormatCode(const char *f) {
  struct {
    const char *name;
    uint32_t code;
  } static const FORMATE[] = {
      {"8N1", SERIAL_8N1}, {"8N2", SERIAL_8N2}, {"8E1", SERIAL_8E1}, {"8O1", SERIAL_8O1},
      {"7N1", SERIAL_7N1}, {"7E1", SERIAL_7E1}, {"7O1", SERIAL_7O1}, {"7E2", SERIAL_7E2},
  };
  for (const auto &x : FORMATE)
    if (strcasecmp(f, x.name) == 0) return x.code;
  return 0;
}

void einstellungenLaden() {
  Preferences p;
  if (!p.begin("vt100", true)) {
    Serial.println("[einst] NVS leer -- Vorgaben");
    return;
  }
  // Gespeicherte Werte wie die Konsoleneingabe pruefen: ein kaputter
  // Eintrag (z.B. 0) faellt auf die Vorgabe zurueck.
  g_einst.baud = p.getULong("baud", g_einst.baud);
  if (g_einst.baud < VT_BAUD_MIN || g_einst.baud > VT_BAUD_MAX) g_einst.baud = VT_BAUD_VORGABE;
  String f = p.getString("format", g_einst.format);
  if (einstellungenFormatCode(f.c_str()) != 0) {
    strncpy(g_einst.format, f.c_str(), sizeof(g_einst.format) - 1);
    g_einst.format[sizeof(g_einst.format) - 1] = 0;
  }
  g_einst.zeilen = p.getUChar("zeilen", g_einst.zeilen);
  if (g_einst.zeilen < vt::MIN_ZEILEN || g_einst.zeilen > vt::MAX_ZEILEN) g_einst.zeilen = VT_ZEILEN_VORGABE;
  g_einst.utf8 = p.getBool("utf8", g_einst.utf8);
  g_einst.helligkeit = p.getUChar("hell", g_einst.helligkeit);
  if (g_einst.helligkeit < 1 || g_einst.helligkeit > 100) g_einst.helligkeit = BL_VORGABE_PROZENT;
  g_einst.emulation = p.getUChar("emu", g_einst.emulation);
  if (g_einst.emulation >= (uint8_t)vt::Emulation::ANZAHL) g_einst.emulation = (uint8_t)vt::Emulation::VT100;
  p.end();
}

void einstellungenSpeichern() {
  Preferences p;
  if (!p.begin("vt100", false)) {
    Serial.println("[einst] NVS nicht beschreibbar");
    return;
  }
  p.putULong("baud", g_einst.baud);
  p.putString("format", g_einst.format);
  p.putUChar("zeilen", g_einst.zeilen);
  p.putBool("utf8", g_einst.utf8);
  p.putUChar("hell", g_einst.helligkeit);
  p.putUChar("emu", g_einst.emulation);
  p.end();
}

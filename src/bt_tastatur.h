// Bluetooth-LE-Tastatur (HID over GATT) als Eingabe des Terminals.
//
// Der ESP32-S3 kann nur Bluetooth LE, kein klassisches Bluetooth: Tastaturen,
// die nur "Bluetooth 3.0"/BR/EDR sprechen, lassen sich nicht koppeln.
//
// Ablauf: Ein eigener Task (NimBLE) sucht, koppelt und verbindet; die
// Tastenberichte kommen ueber eine Queue in btLoop() (loop-Kontext), dort
// uebersetzt tasten::Tastatur sie in VT100-Folgen, die auf den UART gehen.
//
// Neue Tastaturen werden NUR im Kopplungsmodus angenommen (btKoppeln(),
// 60 s). Sonst verbindet sich das Board nur mit bereits gekoppelten
// Tastaturen; eine Gegenstelle, deren Identitaetsadresse nicht gekoppelt
// ist, wird vor der Verschluesselung getrennt. Grund: eine fremde Tastatur
// koennte Befehle in die angeschlossene Shell tippen.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "vt100.h"

enum class BtZustand : uint8_t {
  AUS,        // nichts gekoppelt, kein Kopplungsmodus: Funk bleibt still
  SUCHT,      // wartet auf eine gekoppelte Tastatur
  KOPPELN,    // Kopplungsmodus: sucht neue Tastatur
  VERBINDET,  // Verbindungsaufbau / Kopplung laeuft
  VERBUNDEN,
};

constexpr uint32_t BT_KOPPELN_MS = 60000;

void btInit();
// Im loop() aufrufen: Tastenberichte -> UART, Tastenwiederholung, LEDs
void btLoop(const vt::Terminal &t);
// Kopplungsmodus fuer BT_KOPPELN_MS starten (trennt eine bestehende Verbindung)
void btKoppeln();
// Alle Kopplungen loeschen und trennen
void btVergessen();
// Rohe Berichte auf der USB-Konsole zeigen (Fehlersuche mit fremden Tastaturen)
void btRoh(bool an);
bool btRohAktiv();

BtZustand btZustand();
const char *btZustandText(BtZustand z);
// Anzuzeigender Kopplungs-PIN (0 = keiner)
uint32_t btPasskey();
// Restzeit des Kopplungsmodus in Sekunden (0 = aus)
uint32_t btKoppelnRest();
int btAnzahlGekoppelt();
// Name der verbundenen bzw. zuletzt gefundenen Tastatur ("" = unbekannt)
const char *btName();
// Eine Zeile fuer Info-Seite und Konsole
void btStatusZeile(char *buf, size_t n);

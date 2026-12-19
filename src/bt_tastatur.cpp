#include "bt_tastatur.h"

#include <Arduino.h>
#include <NimBLEDevice.h>

#include "anzeige.h"
#include "config.h"
#include "einstellungen.h"
#include "tasten.h"
#include "uart_term.h"

namespace {

const NimBLEUUID UUID_HID((uint16_t)0x1812);
const NimBLEUUID UUID_PROTOKOLL((uint16_t)0x2A4E);   // Protocol Mode
const NimBLEUUID UUID_BOOT_EIN((uint16_t)0x2A22);    // Boot Keyboard Input Report
const NimBLEUUID UUID_BOOT_AUS((uint16_t)0x2A32);    // Boot Keyboard Output Report (LEDs)
const NimBLEUUID UUID_BERICHT((uint16_t)0x2A4D);     // Report
const NimBLEUUID UUID_BERICHT_REF((uint16_t)0x2908); // Report Reference

// Appearance-Werte (Bluetooth Assigned Numbers): 0x03C0 HID allgemein,
// 0x03C1 Tastatur, 0x03C2 Maus.
constexpr uint16_t APP_HID = 0x03C0, APP_TASTATUR = 0x03C1;

struct Bericht {
  uint8_t laenge;
  uint8_t daten[15];
};

QueueHandle_t s_queue = nullptr;
NimBLEClient *s_client = nullptr;

volatile BtZustand s_zustand = BtZustand::AUS;
volatile bool s_koppeln_anfrage = false;
volatile bool s_vergessen_anfrage = false;
volatile uint32_t s_koppeln_bis = 0;  // millis(); 0 = Kopplungsmodus aus
volatile uint32_t s_passkey = 0;
volatile bool s_getrennt = false;     // fuer btLoop: Tasten loslassen
volatile bool s_roh = false;
volatile int s_gekoppelt = 0;

// Kandidat aus dem Scan, abgeholt vom BT-Task
portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
NimBLEAddress s_ziel;
volatile bool s_ziel_da = false;
char s_name[32] = "";
char s_ziel_name[32] = "";

// LEDs: btLoop setzt den Wunsch, der BT-Task schreibt ihn
NimBLERemoteCharacteristic *s_led = nullptr;
volatile uint8_t s_led_wert = 0;
volatile bool s_led_schreiben = false;
// Nur Berichte dieser Laenge sind Tastaturberichte (Boot: 8)
volatile bool s_boot = false;

// Abgewiesene Adressen (nicht gekoppelt), damit eine fremde HID-Gegenstelle
// mit rotierender Adresse nicht jede Suchrunde erneut angesprochen wird.
constexpr int ABGEWIESEN_MAX = 8;
NimBLEAddress s_abgewiesen[ABGEWIESEN_MAX];
int s_abgewiesen_pos = 0;

tasten::Tastatur s_tastatur;

bool koppelnAktiv() { return s_koppeln_bis != 0; }

// Name nur mit druckbaren ASCII-Zeichen uebernehmen: er kommt von fremden
// Geraeten und landet auf Konsole und Display.
void druckbar(char *ziel, size_t n, const std::string &quelle) {
  size_t j = 0;
  for (char c : quelle) {
    if (j + 1 >= n) break;
    ziel[j++] = (c >= 0x20 && c < 0x7F) ? c : '?';
  }
  ziel[j] = 0;
}

bool abgewiesen(const NimBLEAddress &a) {
  for (const auto &x : s_abgewiesen)
    if (x == a) return true;
  return false;
}

void abweisen(const NimBLEAddress &a) {
  s_abgewiesen[s_abgewiesen_pos] = a;
  s_abgewiesen_pos = (s_abgewiesen_pos + 1) % ABGEWIESEN_MAX;
}

// ---- Notify: laeuft im NimBLE-Host-Task -> nur in die Queue -------------
void beiBericht(NimBLERemoteCharacteristic *, uint8_t *d, size_t n, bool) {
  if (!s_queue || !d) return;
  Bericht b;
  b.laenge = (uint8_t)(n > sizeof(b.daten) ? sizeof(b.daten) : n);
  memcpy(b.daten, d, b.laenge);
  xQueueSend(s_queue, &b, 0);  // voll: Bericht verwerfen statt den Stack anzuhalten
}

class SuchRueckrufe : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice *dev) override {
    if (s_ziel_da || !dev->isConnectable()) return;
    const NimBLEAddress a = dev->getAddress();
    const uint16_t app = dev->haveAppearance() ? dev->getAppearance() : 0;
    const bool hid = dev->isAdvertisingService(UUID_HID) || app == APP_HID || app == APP_TASTATUR;
    bool nehmen = false;
    if (koppelnAktiv()) {
      // Maeuse u.ae. (Appearance 0x03C2..) nicht als Tastatur koppeln
      nehmen = hid && (app == 0 || app == APP_HID || app == APP_TASTATUR);
    } else {
      // Gekoppelt, oder eine aufloesbare Zufallsadresse mit HID: die ist
      // vielleicht eine gekoppelte Tastatur; geprueft wird nach dem Verbinden.
      nehmen = NimBLEDevice::isBonded(a) || (a.isRpa() && hid && !abgewiesen(a));
    }
    if (!nehmen) return;
    portENTER_CRITICAL(&s_mux);
    s_ziel = a;
    druckbar(s_ziel_name, sizeof(s_ziel_name), dev->getName());
    s_ziel_da = true;
    portEXIT_CRITICAL(&s_mux);
    NimBLEDevice::getScan()->stop();
  }
} s_such_rueckrufe;

class ClientRueckrufe : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient *, int grund) override {
    Serial.printf("[bt] Verbindung getrennt (Grund 0x%X)\r\n", grund);
    s_led = nullptr;
    s_getrennt = true;
  }
  uint32_t onPassKeyDisplay(NimBLEConnInfo &) override {
    const uint32_t pin = esp_random() % 1000000;
    s_passkey = pin;
    Serial.printf("[bt] Kopplung: an der Tastatur %06lu tippen, dann Enter\r\n", (unsigned long)pin);
    return pin;
  }
  void onConfirmPasskey(NimBLEConnInfo &info, uint32_t pin) override {
    // Numerischer Vergleich: die Tastatur hat kein Display, kommt praktisch
    // nicht vor. Nur im Kopplungsmodus zustimmen.
    Serial.printf("[bt] Kopplung: Zahl %06lu bestaetigt\r\n", (unsigned long)pin);
    NimBLEDevice::injectConfirmPasskey(info, koppelnAktiv());
  }
  void onAuthenticationComplete(NimBLEConnInfo &info) override {
    s_passkey = 0;
    Serial.printf("[bt] Verschluesselt: %s, gekoppelt: %s, authentisiert: %s\r\n", info.isEncrypted() ? "ja" : "nein",
                  info.isBonded() ? "ja" : "nein", info.isAuthenticated() ? "ja" : "nein");
  }
} s_client_rueckrufe;

// Berichte abonnieren. Bevorzugt das Boot-Protokoll (feste 8 Byte, jede
// HOGP-Tastatur mit Boot-Unterstuetzung kann es); sonst die Input-Reports
// im Report-Protokoll, von denen nur 8-Byte-Berichte ausgewertet werden.
bool abonnieren() {
  NimBLERemoteService *hid = s_client->getService(UUID_HID);
  if (!hid) {
    Serial.print("[bt] kein HID-Dienst (0x1812)\r\n");
    return false;
  }
  NimBLERemoteCharacteristic *boot = hid->getCharacteristic(UUID_BOOT_EIN);
  NimBLERemoteCharacteristic *proto = hid->getCharacteristic(UUID_PROTOKOLL);
  if (boot && boot->canNotify() && proto) {
    const uint8_t boot_protokoll = 0;
    if (proto->writeValue(&boot_protokoll, 1, false) && boot->subscribe(true, beiBericht)) {
      s_boot = true;
      s_led = hid->getCharacteristic(UUID_BOOT_AUS);
      Serial.printf("[bt] Boot-Protokoll, LEDs %s\r\n", s_led ? "ja" : "nein");
      return true;
    }
    Serial.print("[bt] Boot-Protokoll abgelehnt, versuche Report-Protokoll\r\n");
    const uint8_t report_protokoll = 1;
    proto->writeValue(&report_protokoll, 1, false);
  }
  s_boot = false;
  int abonniert = 0, ausgabe = 0;
  NimBLERemoteCharacteristic *led = nullptr;
  for (NimBLERemoteCharacteristic *c : hid->getCharacteristics(true)) {
    if (c->getUUID() != UUID_BERICHT) continue;
    int id = -1, typ = -1;
    if (NimBLERemoteDescriptor *ref = c->getDescriptor(UUID_BERICHT_REF)) {
      const NimBLEAttValue v = ref->readValue();
      if (v.size() >= 2) {
        id = v.data()[0];
        typ = v.data()[1];
      }
    }
    if (typ == 2) {  // Output: bei genau einem ist es der LED-Bericht
      ++ausgabe;
      led = c;
    }
    if ((typ == 1 || typ == -1) && c->canNotify() && c->subscribe(true, beiBericht)) ++abonniert;
    Serial.printf("[bt] Report ID %d Typ %d\r\n", id, typ);
  }
  s_led = ausgabe == 1 ? led : nullptr;
  Serial.printf("[bt] Report-Protokoll: %d Input-Reports abonniert\r\n", abonniert);
  return abonniert > 0;
}

void verbinden(const NimBLEAddress &ziel, const char *name) {
  const bool koppeln = koppelnAktiv();
  s_zustand = BtZustand::VERBINDET;
  Serial.printf("[bt] verbinde mit %s \"%s\"%s\r\n", ziel.toString().c_str(), name, koppeln ? " (Kopplung)" : "");
  if (!s_client->connect(ziel)) {
    Serial.print("[bt] Verbindung fehlgeschlagen\r\n");
    return;
  }
  // Ausserhalb des Kopplungsmodus nur gekoppelte Gegenstellen: die
  // Identitaetsadresse kennt der Stack hier schon (aufgeloeste RPA).
  const NimBLEAddress id = s_client->getConnInfo().getIdAddress();
  if (!koppeln && !NimBLEDevice::isBonded(id)) {
    Serial.printf("[bt] %s ist nicht gekoppelt -- getrennt (\"bt koppeln\" fuer neue Tastaturen)\r\n",
                  id.toString().c_str());
    abweisen(ziel);
    s_client->disconnect();
    return;
  }
  if (!s_client->secureConnection()) {
    Serial.print("[bt] Verschluesselung/Kopplung fehlgeschlagen\r\n");
    s_passkey = 0;
    s_client->disconnect();
    return;
  }
  if (!abonnieren()) {
    s_client->disconnect();
    return;
  }
  portENTER_CRITICAL(&s_mux);
  strncpy(s_name, name[0] ? name : "(ohne Namen)", sizeof(s_name) - 1);
  s_name[sizeof(s_name) - 1] = 0;
  portEXIT_CRITICAL(&s_mux);
  s_koppeln_bis = 0;
  s_gekoppelt = NimBLEDevice::getNumBonds();
  s_led_schreiben = true;  // Feststell/Num-Zustand an die Tastatur
  Serial.printf("[bt] Tastatur \"%s\" verbunden\r\n", s_name);
}

void suche(bool an) {
  NimBLEScan *scan = NimBLEDevice::getScan();
  if (an && !scan->isScanning()) {
    // 30 s je Runde: der Duplikatfilter merkt sich jede Adresse bis zum
    // Neustart, eine spaeter aufwachende Tastatur waere sonst unsichtbar.
    scan->start(30000, false, true);
  } else if (!an && scan->isScanning()) {
    scan->stop();
  }
}

void btAufgabe(void *) {
  for (;;) {
    const bool verbunden = s_client->isConnected();
    if (s_vergessen_anfrage) {
      s_vergessen_anfrage = false;
      s_koppeln_bis = 0;
      suche(false);
      if (verbunden) s_client->disconnect();
      NimBLEDevice::deleteAllBonds();
      s_gekoppelt = 0;
      s_name[0] = 0;
      Serial.print("[bt] alle Kopplungen geloescht\r\n");
    }
    if (s_koppeln_anfrage) {
      s_koppeln_anfrage = false;
      s_koppeln_bis = (millis() + BT_KOPPELN_MS) | 1;
      s_ziel_da = false;
      suche(false);
      if (verbunden) s_client->disconnect();
      Serial.printf("[bt] Kopplungsmodus %lu s: Tastatur jetzt in den Kopplungsmodus bringen\r\n",
                    (unsigned long)(BT_KOPPELN_MS / 1000));
    }
    if (koppelnAktiv() && (int32_t)(millis() - s_koppeln_bis) >= 0) {
      s_koppeln_bis = 0;
      s_passkey = 0;
      Serial.print("[bt] Kopplungsmodus abgelaufen\r\n");
    }

    if (!s_client->isConnected()) {
      if (s_ziel_da) {
        NimBLEAddress ziel;
        char name[sizeof(s_ziel_name)];
        portENTER_CRITICAL(&s_mux);
        ziel = s_ziel;
        memcpy(name, s_ziel_name, sizeof(name));
        portEXIT_CRITICAL(&s_mux);
        suche(false);
        verbinden(ziel, name);
        s_ziel_da = false;
      } else {
        suche(koppelnAktiv() || NimBLEDevice::getNumBonds() > 0);
      }
    } else if (s_led_schreiben && s_led) {
      s_led_schreiben = false;
      const uint8_t w = s_led_wert;
      s_led->writeValue(&w, 1, !s_led->canWriteNoResponse());
    }

    if (s_client->isConnected())
      s_zustand = BtZustand::VERBUNDEN;
    else if (koppelnAktiv())
      s_zustand = BtZustand::KOPPELN;
    else
      s_zustand = NimBLEDevice::getNumBonds() > 0 ? BtZustand::SUCHT : BtZustand::AUS;
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

// Eingetipptes: mit lokalem Echo, falls eingestellt. Jede gesendete Taste
// holt die Ansicht aus dem Verlauf zurueck ans Ende.
void senden(const char *d, size_t n, void *ctx) {
  static_cast<vt::Terminal *>(ctx)->ansichtEnde();
  uartEingabe(reinterpret_cast<const uint8_t *>(d), n);
}

// Umschalt+Bild auf/ab: eine halbe Bildschirmhoehe im Verlauf
void blaettern(int richtung, void *ctx) {
  vt::Terminal *t = static_cast<vt::Terminal *>(ctx);
  t->blaettern(richtung * (t->zeilen() / 2));
}

}  // namespace

void btInit() {
  s_queue = xQueueCreate(32, sizeof(Bericht));
  NimBLEDevice::init(FW_NAME);
  // Kopplung mit Schutz gegen Mithoeren (MITM) und Secure Connections. Das
  // Board zeigt den PIN, die Tastatur tippt ihn (Passkey Entry); Tastaturen
  // ohne Tasten fuer Ziffern koppeln ohne PIN ("Just Works").
  NimBLEDevice::setSecurityAuth(true, true, true);
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);
  s_client = NimBLEDevice::createClient();
  s_client->setClientCallbacks(&s_client_rueckrufe, false);
  s_client->setConnectTimeout(5000);
  NimBLEScan *scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(&s_such_rueckrufe, false);
  scan->setActiveScan(true);  // Scan-Antwort enthaelt meist den Namen
  scan->setInterval(100);
  scan->setWindow(50);
  scan->setDuplicateFilter(true);
  scan->setMaxResults(0);  // nur melden, keine Trefferliste (sonst waechst sie unbegrenzt)
  s_gekoppelt = NimBLEDevice::getNumBonds();
  xTaskCreatePinnedToCore(btAufgabe, "bt", 6144, nullptr, 2, nullptr, 0);
  Serial.printf("[bt] BLE-Tastatur: %d gekoppelt%s\r\n", (int)s_gekoppelt,
                s_gekoppelt ? ", warte auf Verbindung" : " -- \"bt koppeln\" oder Knopf auf der Info-Seite");
}

// Bewegungstasten passend zur Emulation (der VT52-Modus des VT100 sendet
// wie ein VT52)
tasten::Pfeile pfeileFuer(const vt::Terminal &t) {
  if (t.vt52Modus()) return tasten::Pfeile::VT52;
  switch (t.emulation()) {
    case vt::Emulation::TTY: return tasten::Pfeile::KEINE;
    case vt::Emulation::VT52: return tasten::Pfeile::VT52;
    case vt::Emulation::ADM3A: return tasten::Pfeile::ADM3A;
    case vt::Emulation::HZ1500: return tasten::Pfeile::HZ1500;
    default: return tasten::Pfeile::VT100;
  }
}

void btLoop(vt::Terminal &t) {
  tasten::Optionen o;
  o.layout = g_einst.layout_us ? tasten::Layout::US : tasten::Layout::DE;
  o.utf8 = g_einst.utf8;
  o.pfeile = pfeileFuer(t);
  o.cursor_anwendung = t.cursorTastenAnwendung();
  o.block_anwendung = t.blockAnwendung();
  o.lnm = t.zeilenvorschubModus() || g_einst.enter_crlf;
  o.backspace_bs = g_einst.bs_08;
  o.blaettern = blaettern;
  const uint32_t jetzt = millis();

  if (s_getrennt) {
    s_getrennt = false;
    s_tastatur.loslassen();
  }
  Bericht b;
  while (s_queue && xQueueReceive(s_queue, &b, 0) == pdTRUE) {
    if (s_roh) {
      Serial.print("[bt] Bericht:");
      for (int i = 0; i < b.laenge; ++i) Serial.printf(" %02X", b.daten[i]);
      Serial.print("\r\n");
    }
    // Im Report-Protokoll kommen auch Medientasten u.ae. (andere Laenge)
    if (!s_boot && b.laenge != 8) continue;
    const uint32_t leds = s_tastatur.ledZaehler();
    s_tastatur.bericht(b.daten, b.laenge, jetzt, o, senden, &t);
    if (s_tastatur.ledZaehler() != leds) {
      s_led_wert = s_tastatur.leds();
      s_led_schreiben = true;
    }
  }
  s_tastatur.takt(jetzt, o, senden, &t);
  // Num-Lock ist anfangs an; die Tastatur erfaehrt es nach dem Verbinden
  s_led_wert = s_tastatur.leds();
}

void btKoppeln() {
  s_koppeln_anfrage = true;
  anzeigeSeite(Seite::INFO);
}

void btVergessen() { s_vergessen_anfrage = true; }
void btRoh(bool an) { s_roh = an; }
bool btRohAktiv() { return s_roh; }
BtZustand btZustand() { return s_zustand; }
uint32_t btPasskey() { return s_passkey; }
int btAnzahlGekoppelt() { return s_gekoppelt; }
const char *btName() { return s_name; }

uint32_t btKoppelnRest() {
  const uint32_t bis = s_koppeln_bis;
  if (bis == 0) return 0;
  const int32_t rest = (int32_t)(bis - millis());
  return rest > 0 ? (uint32_t)(rest + 999) / 1000 : 0;
}

const char *btZustandText(BtZustand z) {
  switch (z) {
    case BtZustand::AUS: return "nicht gekoppelt";
    case BtZustand::SUCHT: return "wartet auf Tastatur";
    case BtZustand::KOPPELN: return "Kopplungsmodus";
    case BtZustand::VERBINDET: return "verbindet";
    case BtZustand::VERBUNDEN: return "verbunden";
  }
  return "?";
}

void btStatusZeile(char *buf, size_t n) {
  const BtZustand z = btZustand();
  int k = snprintf(buf, n, "Tastatur (BLE): %s", btZustandText(z));
  if (k < 0 || (size_t)k >= n) return;
  if (z == BtZustand::VERBUNDEN && s_name[0]) k += snprintf(buf + k, n - k, " \"%s\"", s_name);
  else if (z == BtZustand::KOPPELN) k += snprintf(buf + k, n - k, ", noch %lu s", (unsigned long)btKoppelnRest());
  if (k < 0 || (size_t)k >= n) return;
  if (btPasskey()) k += snprintf(buf + k, n - k, ", PIN %06lu tippen + Enter", (unsigned long)btPasskey());
  if (k < 0 || (size_t)k >= n) return;
  snprintf(buf + k, n - k, "; %d gekoppelt, Belegung %s", btAnzahlGekoppelt(), g_einst.layout_us ? "US" : "DE");
}

// Telnet-Protokoll (RFC 854/855) fuer die Client-Seite, Arduino-frei und
// auf dem Rechner testbar (test/host/vt100_test.cpp). Trennt den
// Datenstrom vom Server in Nutzdaten (-> Terminal) und Befehle (IAC ...)
// und beantwortet die Optionsverhandlung:
//
//   ECHO (1), SUPPRESS-GO-AHEAD (3)  Server darf: DO; wir selbst: SGA ja
//   TERMINAL-TYPE (24, RFC 1091)     WILL; auf "SEND" der Typ der Emulation
//   NAWS (31, RFC 1073)              WILL; danach Spalten x Zeilen
//   alles andere                     abgelehnt (DONT / WONT)
//
// Geantwortet wird nur, wenn sich der Zustand einer Option aendert -- so
// entstehen keine Endlosschleifen (RFC 854 "Q-Methode" vereinfacht).
// Die Verbindung selbst (TCP) haelt netz.cpp.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace telnet {

// Befehle und Optionen
constexpr uint8_t IAC = 255, DONT = 254, DO = 253, WONT = 252, WILL = 251;
constexpr uint8_t SB = 250, SE = 240;
constexpr uint8_t OPT_BINARY = 0, OPT_ECHO = 1, OPT_SGA = 3, OPT_TTYPE = 24, OPT_NAWS = 31;
constexpr uint8_t TTYPE_IS = 0, TTYPE_SEND = 1;

// Ausgabe an den Server (Antworten der Verhandlung, kodierte Nutzdaten)
typedef void (*SendeFn)(const uint8_t *daten, size_t laenge, void *ctx);
// Nutzdaten vom Server an das Terminal
typedef void (*DatenFn)(const uint8_t *daten, size_t laenge, void *ctx);

class Protokoll {
 public:
  Protokoll();

  void sendeRueckruf(SendeFn fn, void *ctx) { sende_ = fn; sende_ctx_ = ctx; }
  void datenRueckruf(DatenFn fn, void *ctx) { daten_ = fn; daten_ctx_ = ctx; }

  // Neue Verbindung: Zustand zuruecksetzen. terminaltyp z.B. "VT100".
  void start(const char *terminaltyp, int spalten, int zeilen);
  // Terminaltyp oder Groesse geaendert (Emulation/Zeilenzahl umgestellt):
  // ist NAWS vereinbart, geht die neue Groesse sofort an den Server.
  void terminal(const char *terminaltyp, int spalten, int zeilen);

  // Bytes vom Server verarbeiten
  void empfange(const uint8_t *p, size_t n);
  // Nutzdaten zum Server: IAC verdoppeln, ein einzelnes CR als "CR NUL"
  // (NVT-Regel; "CR LF" bleibt). Binaermodus fuer unsere Senderichtung
  // lehnen wir ab, die Regel gilt also immer. Tastatur und
  // Terminal-Antworten gehen hier durch.
  void sende(const uint8_t *p, size_t n);

  // Zustand (fuer info/Tests)
  bool serverEcho() const { return server_echo_; }
  bool nawsAktiv() const { return naws_; }
  uint32_t befehle() const { return befehle_; }

 private:
  enum class Z : uint8_t { DATEN, IAC_, OPTION, SB_, SB_IAC };

  void option(uint8_t befehl, uint8_t opt);
  void unterverhandlung();
  void antwort(uint8_t befehl, uint8_t opt);
  void sendeNaws();
  void roh(const uint8_t *p, size_t n);
  void datenAusgeben();

  Z z_ = Z::DATEN;
  uint8_t befehl_ = 0;
  uint8_t sb_[32];
  uint8_t sb_len_ = 0;
  bool letztes_cr_ = false;  // "CR NUL" vom Server -> nur CR

  // Vereinbarter Zustand
  bool server_echo_ = false, server_sga_ = false, server_binaer_ = false;
  bool wir_sga_ = false, wir_ttype_ = false, naws_ = false;

  char typ_[16] = "VT100";
  int spalten_ = 80, zeilen_ = 24;
  uint32_t befehle_ = 0;

  // Nutzdaten sammeln und gebuendelt ausgeben
  uint8_t puffer_[128];
  size_t puffer_len_ = 0;

  SendeFn sende_ = nullptr;
  void *sende_ctx_ = nullptr;
  DatenFn daten_ = nullptr;
  void *daten_ctx_ = nullptr;
};

}  // namespace telnet

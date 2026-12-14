// Host-Test fuer das Telnet-Protokoll (src/telnet.cpp), ohne Arduino und
// ohne Netz: der "Server" ist ein Bytefeld, die Antworten werden gesammelt.
// Bauen und starten: test/host/run.sh
#include <stdio.h>
#include <string.h>

#include <string>

#include "../../src/telnet.h"

using namespace telnet;

static int fehler = 0;
static int pruefungen = 0;

#define PRUEFE(bed)                                                        \
  do {                                                                     \
    pruefungen++;                                                          \
    if (!(bed)) {                                                          \
      fehler++;                                                            \
      printf("FEHLER %s:%d: %s\n", __FILE__, __LINE__, #bed);              \
    }                                                                      \
  } while (0)

static std::string an_server;    // was der Client sendet
static std::string ans_terminal;  // Nutzdaten fuer das Terminal

static void sende(const uint8_t *d, size_t n, void *) { an_server.append((const char *)d, n); }
static void daten(const uint8_t *d, size_t n, void *) { ans_terminal.append((const char *)d, n); }

static void neu(Protokoll &p) {
  p.sendeRueckruf(sende, nullptr);
  p.datenRueckruf(daten, nullptr);
  p.start("VT100", 80, 24);
  an_server.clear();
  ans_terminal.clear();
}

static void vom_server(Protokoll &p, std::initializer_list<uint8_t> b) {
  std::string s(b.begin(), b.end());
  p.empfange((const uint8_t *)s.data(), s.size());
}

static std::string bytes(std::initializer_list<uint8_t> b) { return std::string(b.begin(), b.end()); }

static void test_nutzdaten_und_iac() {
  Protokoll p;
  neu(p);
  vom_server(p, {'a', IAC, IAC, 'b'});
  PRUEFE(ans_terminal == bytes({'a', 0xFF, 'b'}));
  PRUEFE(an_server.empty());
  // CR NUL -> nur CR; CR LF bleibt; einzelnes NUL ohne CR bleibt Datenbyte
  ans_terminal.clear();
  vom_server(p, {'x', '\r', 0, 'y', '\r', '\n', 0});
  PRUEFE(ans_terminal == bytes({'x', '\r', 'y', '\r', '\n', 0}));
  // IAC ueber Paketgrenzen hinweg
  ans_terminal.clear();
  vom_server(p, {'1', IAC});
  vom_server(p, {IAC, '2'});
  PRUEFE(ans_terminal == bytes({'1', 0xFF, '2'}));
  // NOP (241) und GA (249) verschwinden
  ans_terminal.clear();
  vom_server(p, {'a', IAC, 241, 'b', IAC, 249});
  PRUEFE(ans_terminal == "ab");
}

static void test_echo_und_sga() {
  Protokoll p;
  neu(p);
  vom_server(p, {IAC, WILL, OPT_ECHO});
  PRUEFE(an_server == bytes({IAC, DO, OPT_ECHO}));
  PRUEFE(p.serverEcho());
  // Wiederholung: keine erneute Antwort (keine Schleife)
  an_server.clear();
  vom_server(p, {IAC, WILL, OPT_ECHO});
  PRUEFE(an_server.empty());
  vom_server(p, {IAC, WONT, OPT_ECHO});
  PRUEFE(an_server == bytes({IAC, DONT, OPT_ECHO}));
  PRUEFE(!p.serverEcho());
  an_server.clear();
  vom_server(p, {IAC, DO, OPT_SGA});
  PRUEFE(an_server == bytes({IAC, WILL, OPT_SGA}));
}

static void test_ttype() {
  Protokoll p;
  neu(p);
  // SEND vor DO TTYPE: nicht beantworten
  vom_server(p, {IAC, SB, OPT_TTYPE, TTYPE_SEND, IAC, SE});
  PRUEFE(an_server.empty());
  vom_server(p, {IAC, DO, OPT_TTYPE});
  PRUEFE(an_server == bytes({IAC, WILL, OPT_TTYPE}));
  an_server.clear();
  vom_server(p, {IAC, SB, OPT_TTYPE, TTYPE_SEND, IAC, SE});
  PRUEFE(an_server == bytes({IAC, SB, OPT_TTYPE, TTYPE_IS}) + "VT100" + bytes({IAC, SE}));
  // Typ umgestellt
  an_server.clear();
  p.terminal("ADM3A", 80, 24);
  PRUEFE(an_server.empty());  // NAWS nicht aktiv -> nichts senden
  vom_server(p, {IAC, SB, OPT_TTYPE, TTYPE_SEND, IAC, SE});
  PRUEFE(an_server == bytes({IAC, SB, OPT_TTYPE, TTYPE_IS}) + "ADM3A" + bytes({IAC, SE}));
  // Zu langer Typ wird gekuerzt, Puffer laeuft nicht ueber
  p.terminal("SEHR-LANGER-TERMINALNAME-XYZ", 80, 24);
  an_server.clear();
  vom_server(p, {IAC, SB, OPT_TTYPE, TTYPE_SEND, IAC, SE});
  PRUEFE(an_server.size() == 4 + 15 + 2);
}

static void test_naws() {
  Protokoll p;
  neu(p);
  vom_server(p, {IAC, DO, OPT_NAWS});
  PRUEFE(an_server == bytes({IAC, WILL, OPT_NAWS, IAC, SB, OPT_NAWS, 0, 80, 0, 24, IAC, SE}));
  PRUEFE(p.nawsAktiv());
  // Groessenaenderung geht sofort raus; 255 wird verdoppelt
  an_server.clear();
  p.terminal("VT100", 255, 40);
  PRUEFE(an_server == bytes({IAC, SB, OPT_NAWS, 0, 255, 255, 0, 40, IAC, SE}));
  an_server.clear();
  vom_server(p, {IAC, DO, OPT_NAWS});
  PRUEFE(an_server.empty());
  vom_server(p, {IAC, DONT, OPT_NAWS});
  PRUEFE(an_server == bytes({IAC, WONT, OPT_NAWS}));
  PRUEFE(!p.nawsAktiv());
}

static void test_unbekannte_optionen() {
  Protokoll p;
  neu(p);
  vom_server(p, {IAC, DO, 39});     // NEW-ENVIRON
  vom_server(p, {IAC, WILL, 5});    // STATUS
  vom_server(p, {IAC, DO, OPT_BINARY});
  PRUEFE(an_server == bytes({IAC, WONT, 39, IAC, DONT, 5, IAC, WONT, OPT_BINARY}));
  // Abgelehnte Optionen: WONT/DONT vom Server loest keine Antwort aus
  an_server.clear();
  vom_server(p, {IAC, WONT, 5, IAC, DONT, 39});
  PRUEFE(an_server.empty());
  // Unbekannte Unterverhandlung (auch ueberlang, mit IAC IAC) wird verworfen
  std::string sb = bytes({IAC, SB, 39});
  for (int i = 0; i < 100; ++i) sb += 'x';
  sb += bytes({IAC, IAC, IAC, SE, 'o', 'k'});
  p.empfange((const uint8_t *)sb.data(), sb.size());
  PRUEFE(an_server.empty());
  PRUEFE(ans_terminal == "ok");
}

static void test_senden() {
  Protokoll p;
  neu(p);
  const uint8_t d[] = {'a', 0xFF, '\r', 'b', '\r', '\n', '\r'};
  p.sende(d, sizeof(d));
  PRUEFE(an_server == bytes({'a', IAC, IAC, '\r', 0, 'b', '\r', '\n', '\r', 0}));
  // Lange Eingabe nur aus 0xFF: jedes Byte verdoppelt, nichts geht verloren
  an_server.clear();
  uint8_t viele[200];
  memset(viele, 0xFF, sizeof(viele));
  p.sende(viele, sizeof(viele));
  PRUEFE(an_server == std::string(400, (char)0xFF));
}

static void test_start_setzt_zurueck() {
  Protokoll p;
  neu(p);
  vom_server(p, {IAC, WILL, OPT_ECHO, IAC, DO, OPT_NAWS, IAC});  // halbes IAC am Ende
  p.start("VT52", 80, 24);
  PRUEFE(!p.serverEcho());
  PRUEFE(!p.nawsAktiv());
  ans_terminal.clear();
  vom_server(p, {'z'});  // darf nicht als Befehl nach dem alten IAC gelten
  PRUEFE(ans_terminal == "z");
}

int main() {
  test_nutzdaten_und_iac();
  test_echo_und_sga();
  test_ttype();
  test_naws();
  test_unbekannte_optionen();
  test_senden();
  test_start_setzt_zurueck();
  printf("telnet: %d Pruefungen, %d Fehler\n", pruefungen, fehler);
  return fehler == 0 ? 0 : 1;
}

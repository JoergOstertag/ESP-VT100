@~/bin/claude/claude-config/CLAUDE-embedded.md

# ESP-Terminal

- Board: Sunton/Guition JC3248W535C, dasselbe wie `kangoo-display`
  (github.com/JoergOstertag/esp, `kangoo-display/`). Treiberfragen zum
  Display/Touch zuerst dort nachsehen.
- Git-Repository mit oeffentlichem Ziel (GitHub). Keine Zugangsdaten, keine
  rechnerspezifischen Werte ins Repository; Push nur auf Ansage.
- Seit 0.4.0 mit WLAN, OTA, Weboberflaeche, JSON-API und den Konsolen-/
  WLAN-Bausteinen aus `~/git/esp/global` (Nutzerentscheidung
  2026-12-13: "vt100 soll wlan und ota und USB Seriell bedienung bekommen.
  EINfach alles sinnvolle aus global"). Damit gelten alle WLAN-, OTA-,
  Web- und API-Regeln; das Repository baut nur noch in dieser
  Arbeitsumgebung. Passwoerter kommen beim Bauen aus
  `~/bin/claude/config/esp-flash/` und landen nie im Repository.
- `src/vt100.{h,cpp}`, `src/emulationen.cpp`, `src/tasten.{h,cpp}` und
  `src/telnet.{h,cpp}` bleiben Arduino-frei; jede Aenderung dort mit
  `test/host/run.sh` pruefen (unter Windows in der Cygwin-Shell).
- Emulationen werden in historischer Reihenfolge ergaenzt (Fahrplan in
  `TODO.txt`); `vt::Emulation`-Werte stehen im NVS, nur hinten anfuegen.
- Telnet-Client (0.7.0) nutzt das WLAN aus `src/net.cpp`; Ziel/Port im
  NVS (Konsole `telnet`, Startseite der Weboberflaeche).

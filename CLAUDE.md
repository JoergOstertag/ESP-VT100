@~/bin/claude/claude-config/CLAUDE-embedded.md

# ESP-VT100

- Board: Sunton/Guition JC3248W535C, dasselbe wie `kangoo-display`
  (svn://nas-1/trunk/bin/claude/esp/kangoo-display). Treiberfragen zum
  Display/Touch zuerst dort nachsehen.
- Git-Repository mit oeffentlichem Ziel (GitHub). Keine Zugangsdaten, keine
  rechnerspezifischen Werte ins Repository; Push nur auf Ansage.
- Bewusst eigenstaendig: keine Abhaengigkeit von `~/bin/claude/esp/global`.
- WLAN seit 0.4.0 (Konfigurationsseite Port 80, Telnet-Client): die WLAN-
  und Web-Regeln greifen. Bewusst kein OTA und keine JSON-API (README
  "Umfang"). Zugangsdaten nur im NVS (Konsole/Webseite), nie im Repository.
- `src/vt100.{h,cpp}`, `src/emulationen.cpp` und `src/telnet.{h,cpp}`
  bleiben Arduino-frei; jede
  Aenderung dort mit `test/host/run.sh` pruefen (unter Windows in der
  Cygwin-Shell).
- Emulationen werden in historischer Reihenfolge ergaenzt (Fahrplan in
  `TODO.txt`); `vt::Emulation`-Werte stehen im NVS, nur hinten anfuegen.

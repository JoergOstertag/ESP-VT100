@~/bin/claude/claude-config/CLAUDE-embedded.md

# ESP-Terminal

- Board: Sunton/Guition JC3248W535C, dasselbe wie `kangoo-display`
  (svn://nas-1/trunk/bin/claude/esp/kangoo-display). Treiberfragen zum
  Display/Touch zuerst dort nachsehen.
- Git-Repository mit oeffentlichem Ziel (GitHub). Keine Zugangsdaten, keine
  rechnerspezifischen Werte ins Repository; Push nur auf Ansage.
- Seit 0.4.0 mit WLAN, OTA, Weboberflaeche, JSON-API und den Konsolen-/
  WLAN-Bausteinen aus `~/bin/claude/esp/global` (Nutzerentscheidung
  2026-12-13: "vt100 soll wlan und ota und USB Seriell bedienung bekommen.
  EINfach alles sinnvolle aus global"). Damit gelten alle WLAN-, OTA-,
  Web- und API-Regeln; das Repository baut nur noch in dieser
  Arbeitsumgebung. Passwoerter kommen beim Bauen aus
  `~/bin/claude/config/esp-flash/` und landen nie im Repository.
- `src/vt100.{h,cpp}` bleibt Arduino-frei; jede Aenderung dort mit
  `test/host/run.sh` pruefen (unter Windows in der Cygwin-Shell).

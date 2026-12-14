# ESP-VT100

VT100-Terminal auf dem **Sunton/Guition JC3248W535C** (ESP32-S3, 3,5" IPS
320x480, QSPI-Controller AXS15231B mit kapazitivem Touch, 8 MB PSRAM,
16 MB Flash) -- dasselbe Board wie im Projekt `kangoo-display`.

Was am UART-Anschluss des Boards ankommt, wird als VT100/ANSI-Terminal mit
80x24 Zeichen dargestellt -- oder, umschaltbar, als eines der aelteren
Terminals Glass-TTY, DEC VT52, ADM-3A oder Hazeltine 1500. Antworten des Terminals (Geraetekennung,
Cursorposition) gehen auf demselben UART zurueck. Statt des UART kann eine
**Telnet-Verbindung ueber WLAN** die Quelle sein (Server und Port auf der
Konfigurationsseite im Browser oder an der Konsole). Bedient wird ueber die
USB-Konsole und die Konfigurationsseite; per Wischen zeigt das Display eine
Info-Seite und eine Zeichnung der Rueckseite mit allen Steckern.

## Verwendete Hardware

Entwickelt und geflasht auf genau diesem Board:

| | |
|-|-|
| Board | **Guition JC3248W535C** (auch unter "Sunton" verkauft). Das `C` steht bei diesen Boards fuer die Fassung mit kapazitivem Touch; das Herstellerdatenblatt fuehrt sie als `JC3248W535C_I_Y` |
| Display | 3,5", 320x480, Controller **AXS15231B** (Display und Touch in einem Chip), angebunden per QSPI; Touch per I2C an Adresse 0x3B |
| Prozessor | ESP32-S3; Modulaufdruck am verwendeten Board `XH-S3E N16R8` (das Herstellerdatenblatt nennt ESP32-S3-WROOM-1 -- je nach Charge verschieden) |
| Speicher | 16 MB Flash, 8 MB PSRAM (am Geraet mit `info` bestaetigt) |
| Versorgung | 5 V ueber USB-C, laut Hersteller etwa 150 mA |
| Getestetes Exemplar | "Kangoo-Display-2", erster Lauf 2026-12-13 (siehe `CHANGES.txt`) |

Unterlagen:
- Herstellerdatenblatt JC3248W535:
  https://cdn.static.spotpear.com/uploads/picture/learn/ESP32/esp32-s3-touch-3.5/JC3248W535-Specifications-EN.pdf
- AXS15231B-Datenblatt (bei Espressif):
  https://dl.espressif.com/AE/esp_iot_solution/AXS15231B_Datasheet_V0.5_20230306.pdf
- Bezugsquelle, wie in `boards/jc3248w535c.json` hinterlegt:
  https://www.aliexpress.com/item/1005007566332450.html

Andere 3,5"-Boards mit AXS15231B (z.B. von Waveshare) sind anders
belegt -- Pins in `src/config.h` dann nicht uebernehmen, ohne sie zu
pruefen.

## Anschluss

![Rueckseite des JC3248W535C mit allen Steckern](doc/stecker.svg)

Dieselbe Zeichnung zeigt das Display als dritte Wischseite. Lage und
Beschriftung sind vom Siebdruck auf dem Foto der Rueckseite abgelesen
(`kangoo-display`, `img/board3-jc3248w535c.jpg`); die Zeichnung ist
schematisch, nicht massstaeblich. Quelle ist `src/stecker_bild.h`,
`doc/stecker.svg` wird daraus mit `test/host/run.sh --svg` erzeugt.

| Stecker | Pins (Siebdruck)                           | Verwendung                    |
|---------|--------------------------------------------|-------------------------------|
| P1      | GND, RX, TX, +5V                           | Terminal-Eingang (UART)       |
| P2      | IO5, IO6, IO7, IO15, IO16, IO46, IO9, IO14 | frei; IO5/IO6 siehe unten     |
| P3, P4  | GND, 3V3, IO17, IO18 (beide gleich)        | frei                          |
| P5      | B-, BAT+                                   | 1S-Lithium-Akku               |
| P6      | SPEAK                                      | Lautsprecher                  |
| TF1     | microSD: CS 10, SCK 12, MOSI 11, MISO 13   | von dieser Firmware ungenutzt |
| USB-C   | natives USB                                | Konsole, Flashen, Versorgung  |

IO5 und IO6 auf P2 sind nicht ganz frei: in `kangoo-display` gemessen
liegt an IO5 die Akkuspannung ueber einen Teiler (1,72) und an IO6 die
Ladeanzeige der Ladeschaltung.

### UART-Anschluss P1

| P1-Pin | GPIO | Anschluss an die Gegenstelle |
|--------|-----:|------------------------------|
| GND    |    - | GND                          |
| RX     |   44 | deren TX                     |
| TX     |   43 | deren RX                     |
| +5V    |    - | nicht noetig (Versorgung)    |

Pegel 3,3 V. Eine Gegenstelle mit RS-232-Pegeln (+-12 V) braucht einen
Pegelwandler; 5-V-TTL braucht einen Spannungsteiler oder Pegelwandler am
RX-Eingang.

**RS232-Adapter:** Schaltplan, Verdrahtung eines Fertigmoduls, Stueckliste
und Bauanleitung stehen in [`doc/rs232/`](doc/rs232/README.md). Der
Adapter haengt an P3/P4 (dort gibt es 3,3 V, an P1 nur 5 V) und braucht
die Firmware-Umgebung `jc3248w535c_p3`.

![RS232-Adapter, Schaltplan](doc/rs232/schaltplan.svg)

Dass P1 die Beschriftung RX/TX traegt, zeigt der Siebdruck. Dass dort
GPIO44 (U0RXD) und GPIO43 (U0TXD) anliegen, stammt aus den
Community-Angaben zum Board und ist **noch nicht am Board nachgemessen**
(TODO). Die Pins lassen sich in `platformio.ini` ueberschreiben. Fuer P3/P4
(RX IO17, TX IO18) gibt es dafuer schon die Umgebung `jc3248w535c_p3`:

```
pio run -e jc3248w535c_p3 -t upload
```

Der ROM-Bootloader schreibt beim Einschalten einige Zeilen mit 115200 Baud
auf U0TXD -- die Gegenstelle sieht diese Startmeldung einmal.

### Uebrige Pinbelegung (fest auf dem Board)

| Funktion           |           GPIO |
|--------------------|---------------:|
| Display QSPI CS    |             45 |
| Display QSPI SCK   |             47 |
| Display QSPI D0-D3 | 21, 48, 40, 39 |
| Beleuchtung (PWM)  |              1 |
| Touch I2C SDA      |              4 |
| Touch I2C SCL      |              8 |
| BOOT-Taster        |              0 |

Die Tabelle steht im Code einmal in `src/board_info.h` und erscheint in der
Startmeldung, bei `info` und auf der Info-Seite des Displays.

## Bedienung

USB-Kabel an den Rechner, serielles Terminal mit 115200 Baud (das Board hat
natives USB, der Port heisst unter Linux `/dev/ttyACM0`, unter Windows COMx).
Befehle sind ganze Woerter mit Enter; Enter allein zeigt die Hilfe.

```
help                    # alle Befehle
info                    # Firmware, Board, Einstellungen, Zaehler, Pinbelegung
baud 9600               # Baudrate der Terminal-Schnittstelle (gespeichert)
format 7E1              # Datenformat: 8N1 8N2 8E1 8O1 7N1 7E1 7O1 7E2
zeilen 40               # Zeilenzahl 10..40 (24 = VT100)
utf8 aus                # Eingang als Latin-1 statt UTF-8 lesen
hell 60                 # Helligkeit in Prozent
emulation vt52          # Emulation waehlen; ohne Wort: Liste (gespeichert)
reset                   # Terminal zuruecksetzen (wie ESC c)
test                    # Testbild: Farben, Attribute, Linien, Umlaute
senden ls -l            # Text + CR an die Gegenstelle senden
tastatur                # Tastatur an die Gegenstelle (UART/Telnet), Strg-] beendet
telnet 192.168.1.5 23   # Telnet-Ziel speichern und verbinden (Port: 23)
telnet verbinden        # zum gespeicherten Ziel verbinden
telnet auto an          # beim Start und nach Abbruch selbst verbinden
trennen                 # Telnet beenden, der UART ist wieder die Quelle
wlan                    # WLAN-, Zugangspunkt- und Telnet-Zustand
wlan-ssid MeinNetz      # WLAN eintragen (leer: nur eigener Zugangspunkt)
wlan-passwort geheim    # WLAN-Passwort (leer: offenes Netz)
mitlesen an             # empfangene Bytes lesbar auf der Konsole zeigen
seite                   # Display: naechste Seite (Terminal, Info, Stecker)
seite stecker           # Display: Rueckseite mit allen Steckern
neustart                # ESP32 neu starten
```

Baudrate, Format, Zeilenzahl, UTF-8, Helligkeit, Emulation, WLAN- und
Telnet-Einstellungen liegen im NVS und ueberstehen einen Neustart. Vorgabe: 115200 8N1, 80x24, UTF-8 an.
Ein ungueltiger gespeicherter Wert (Baudrate ausserhalb 300..2000000,
Helligkeit 0) faellt beim Start auf die Vorgabe zurueck. Leerzeichen vor
und nach einem Befehl stoeren nicht.

Mit `tastatur` wird das Board zum vollstaendigen Terminal: die Tastatur des
Rechners geht an die Gegenstelle, das Display zeigt deren Ausgabe.

## WLAN, Konfigurationsseite und Telnet

**WLAN.** Ist kein Netz eingetragen, oeffnet das Board einen eigenen
Zugangspunkt `ESP-VT100-xxxx` (xxxx aus der MAC-Adresse). Dessen Passwort
wird beim ersten Start zufaellig erzeugt, im NVS gespeichert und nur auf der
Info-Seite des Displays und bei `info`/`wlan` an der USB-Konsole gezeigt
(nie auf der Webseite). Die Konfigurationsseite ist dann unter
`http://192.168.4.1/` erreichbar. Mit `wlan-ssid` und `wlan-passwort` (oder
auf der Seite) traegt man das Hausnetz ein; kommt es nach 20 s nicht
zustande, geht zusaetzlich der Zugangspunkt auf und das Board versucht das
Hausnetz weiter. Im Hausnetz heisst das Board `esp-vt100` (DHCP-Name und
mDNS: `http://esp-vt100.local/`). Zugangsdaten stehen nur im NVS des
Boards, nie im Quelltext.

**Konfigurationsseite** (Port 80): Zustand von WLAN und Telnet, Telnet-Server
(IP-Adresse oder Name) und Port, "automatisch verbinden", Knoepfe
*Speichern und verbinden*, *Nur speichern*, *Trennen*; darunter SSID und
Passwort des WLANs (das Passwortfeld bleibt leer, leer lassen = unveraendert).
Die Seite hat keine Anmeldung: wer im selben Netz ist, kann die
Einstellungen aendern. Nur in vertrauenswuerdigen Netzen betreiben.

**Telnet.** Steht die Verbindung, ist sie die Quelle des Terminals: Daten
vom Server erscheinen auf dem Display, `tastatur`, `senden` und die
Antworten des Terminals (Geraetekennung, Cursorposition) gehen an den
Server; was waehrenddessen am UART ankommt, wird verworfen und bei `info`
gezaehlt. Nach `trennen` (oder wenn der Server beendet) ist wieder der UART
die Quelle; Meldungen wie `[Telnet: verbunden mit ...]` stehen im Terminal.
Protokoll nach RFC 854: das Board meldet den Terminaltyp der Emulation
(TERMINAL-TYPE, z.B. `VT100`, `VT52`, `ADM3A`, `H1500`, `DUMB` -- der Server
setzt daraus `TERM`) und die Groesse (NAWS, z.B. 80x24, nach `zeilen`
sofort neu). Echo und "Suppress Go-Ahead" uebernimmt der Server; echot er
nicht, zeigt das Terminal die getippten Zeichen selbst an. Andere Optionen
werden abgelehnt. Der Verbindungsaufbau (Namensaufloesung und TCP, hoechstens
5 s) laeuft im Hintergrund, die Anzeige steht dabei nicht. Mit
"automatisch" verbindet das Board nach dem Start und nach einem Abbruch
selbst neu (Wartezeit 5 s, dann verdoppelt bis 2 min); `trennen` pausiert
das bis zum naechsten `telnet`. Telnet ist unverschluesselt -- fuer
Geraete im eigenen Netz (Router, Mailboxen, Konsolenserver, `telnetd`).

Ausprobieren ohne eigenen Server, z.B. auf einem Linux-Rechner:
`socat TCP-LISTEN:2323,reuseaddr,fork EXEC:"bash -li",pty,stderr,setsid,sigint,sane`
und am Board `telnet <rechner-ip> 2323`.

## Display

Auf dem Display gibt es drei Seiten: Terminal, Info (Firmware-Stand,
Board, Einstellungen, USB-Zustand, Zaehler, Pinbelegung) und Stecker
(Rueckseite mit allen Anschluessen, siehe oben). Wischen nach links zeigt
die naechste, nach rechts die vorige Seite; die BOOT-Taste schaltet weiter.
Antippen springt vom Terminal zur Info-Seite und von jeder anderen Seite
zurueck zum Terminal. Der Empfang laeuft dabei weiter.

## Emulationen

In historischer Reihenfolge; Auswahl mit `emulation <name>` an der
USB-Konsole, die Wahl wird gespeichert. Alle teilen Bildspeicher,
Zeichensatz (UTF-8/Latin-1 nach CP437) und Anzeige; jede hat ihren
eigenen Parser. `test` zeichnet ein Testbild mit den Sequenzen der
gewaehlten Emulation.

| Name     | Vorbild                       | Jahr | TERM auf der Gegenstelle |
|----------|-------------------------------|-----:|--------------------------|
| `tty`    | Glass-TTY (Fernschreiber)     | 1963 | `dumb`                   |
| `vt52`   | DEC VT52                      | 1975 | `vt52`                   |
| `adm3a`  | Lear Siegler ADM-3A           | 1976 | `adm3a`                  |
| `hz1500` | Hazeltine 1500                | 1977 | `h1500`                  |
| `vt100`  | DEC VT100 + ANSI/xterm (Vorgabe) | 1978 | `vt100` oder `xterm`  |

- **tty:** druckbare Zeichen, CR, LF (rollt unten), BS, HT, BEL; alles
  andere, auch ESC, wird verschluckt.
- **vt52:** ESC A/B/C/D (Cursor, ohne Rollen), ESC H, ESC I (rollt oben),
  ESC J/K, ESC Y z s (+32), ESC F/G Grafikzeichensatz, ESC Z ->
  `ESC / K`. Kein Zeilenumbruch am rechten Rand (wie das Original).
  Der VT100 kennt denselben Modus: `CSI ?2l` schaltet hinein, `ESC <`
  zurueck (Kennung dann `ESC / Z`).
- **adm3a:** ^H ^J ^K ^L Cursor, ^M, ^^ Home, ^Z Bild loeschen, ^G,
  ESC = z s (+32); mit Zeilenumbruch.
- **hz1500:** Einleitung `~` (oder ESC): ~^Q Spalte Zeile (Werte < 32
  auch +96), ~^R Home, ~^L/~^K hoch/runter, ^P rechts, ^H links, ~^\ Bild
  loeschen, ~^O/~^X bis Zeilen-/Bildende, ~^Z/~^S Zeile einfuegen/loeschen,
  ~^Y halbhell, ~^_ normal. Eine Tilde ist deshalb nicht darstellbar.
  Nicht umgesetzt: Cursorposition lesen (~^E).

Weitere Emulationen (TeleVideo, Wyse, VT220, ANSI-BBS, ...) folgen in
historischer Reihenfolge, Fahrplan in `TODO.txt`.

## Was das Terminal kann (VT100)

- Steuerzeichen: BEL (gelber Rahmen), BS, HT, LF/VT/FF, CR, SO/SI, CAN/SUB
- ESC: 7/8 (Cursor sichern), D/E/M (Index), H (Tab setzen), c (Reset),
  Z (Kennung), `#8` (Testbild E), `(`/`)` Zeichensatz G0/G1 (ASCII, UK,
  DEC-Grafik fuer Linien)
- CSI: Cursor A B C D E F G H f d e a \` (A B E F halten am Rollbereich),
  Loeschen J K X, Einfuegen/Loeschen @ P L M, Rollen S T, Rollbereich r
  (Unterkante hinter der letzten Zeile wird wie bei xterm auf die letzte
  Zeile begrenzt), Tabs I Z g, REP b, s/u, SGR m, DSR n (Status,
  Cursorposition), DA c, DA2 `>c`, DECREQTPARM x, DECSTR
- Modi: Einfuegen (4), LNM (20), `?5` Bild invers, `?6` Ursprung,
  `?7` Zeilenumbruch, `?25` Cursor, `?47`/`?1047`/`?1049` Zweitbild
  (vim, less, top)
- Farben: 8 + 8 helle, 256 Farben und RGB werden auf die 16 abgebildet
  (Schreibweise mit `;` wie bei xterm und mit `:`, auch `38:2::r:g:b`);
  fett und blinkend erscheinen hell, halbhell dunkler
- Zeichen: UTF-8 (oder Latin-1) wird auf den eingebauten 5x7-Font (CP437)
  abgebildet: Umlaute, ss, Rahmen- und Blockzeichen; Unbekanntes und
  ungueltiges UTF-8 (ueberlange Folgen, Surrogate, > U+10FFFF) wird `?`
- OSC/DCS (z.B. Fenstertitel) werden ueberlesen

Nicht unterstuetzte Sequenzen zaehlt `info` mit der zuletzt gesehenen
(nicht druckbare Bytes darin als `?`). Fehlt das PSRAM, bleibt das
Display aus; Terminal und Konsole laufen weiter.
Auf dem Gegenrechner passt `TERM=vt100` (oder `xterm` fuer Farben) mit
`stty rows 24 cols 80`.

## Umfang

WLAN dient seit 0.4.0 der Konfigurationsseite und dem Telnet-Client. Ein
OTA-Update und eine JSON-API gibt es nicht; geflasht wird per USB.

Sie haengt an keiner gemeinsamen Bibliothek aus der Arbeitsumgebung des
Autors und baut deshalb mit einer normalen PlatformIO-Installation.

## Bauen und flashen

```
pio run -e jc3248w535c                 # uebersetzen
pio run -e jc3248w535c -t upload       # per USB flashen (Terminal an P1)
pio run -e jc3248w535c_p3 -t upload    # Terminal an P3/P4 (RS232-Adapter)
pio device monitor -b 115200           # Konsole
test/host/run.sh                       # Host-Tests: Terminalmodell, Telnet, doc/stecker.svg aktuell
test/host/run.sh --svg                 # doc/stecker.svg neu erzeugen
python3 tools/rs232_zeichnungen.py     # doc/rs232/*.svg neu erzeugen
```

In der eigenen Arbeitsumgebung statt `pio` den Wrapper `pio.sh` benutzen
(setzt `PLATFORMIO_CORE_DIR`), zum Flashen `flash.sh -e jc3248w535c`
(prueft vorher, welches Projekt am Port haengt; Kennung in
`tools/project_id.conf`). Unter Windows laeuft `test/host/run.sh` in
Cygwin oder Git Bash mit g++.

Plattform `espressif32@6.12.0` (Arduino-Kern 2.0.17),
`GFX Library for Arduino` exakt 1.6.0 (neuere Fassungen initialisieren
AXS15231B-Panels fehlerhaft, Arduino_GFX Issue 803).

## Aufbau

| Datei                   | Inhalt                                             |
|-------------------------|----------------------------------------------------|
| `src/vt100.{h,cpp}`     | Terminalmodell und VT100-Parser, Arduino-frei      |
| `src/emulationen.cpp`   | TTY, VT52, ADM-3A, Hazeltine 1500, Arduino-frei    |
| `src/anzeige.cpp`       | Zeichnen in den PSRAM-Framebuffer, Cursor, Klingel |
| `src/uart_term.cpp`     | UART1 mit 16-KB-Empfangspuffer, Fehlerzaehler      |
| `src/telnet.{h,cpp}`    | Telnet-Protokoll (IAC, Optionen), Arduino-frei     |
| `src/netz.cpp`          | WLAN, Zugangspunkt, Konfigurationsseite, Telnet    |
| `src/konsole.cpp`       | USB-Konsole, Testbild, Tastatur-Modus              |
| `src/touch.cpp`         | Tippen/Wischen (AXS15231B-Touch), BOOT-Taste       |
| `src/stecker_bild.h`    | Zeichnung der Rueckseite (Display und SVG)         |
| `src/info.cpp`          | Inhalt von `info` und der Info-Seite               |
| `src/einstellungen.cpp` | Einstellungen im NVS                               |
| `test/host/`            | Host-Tests und SVG-Erzeugung, Aufruf `run.sh`      |
| `doc/rs232/`            | RS232-Adapter: Schaltplan, Verdrahtung, Anleitung  |
| `tools/rs232_zeichnungen.py` | erzeugt die Zeichnungen in `doc/rs232/`       |

Darstellung: 80 Spalten zu 6 px = 480 px; die Zeilenhoehe ist 320 px
geteilt durch die Zeilenzahl (24 Zeilen: 13 px, 40 Zeilen: 8 px). Rahmen-
und Blockzeichen werden bis an den Zellenrand gezogen, damit Linien
durchgehen. Das Bild wird hoechstens alle 25 ms uebertragen; nur geaenderte
Zeilen werden neu gezeichnet.

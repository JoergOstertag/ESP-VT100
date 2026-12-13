# ESP-VT100

VT100-Terminal auf dem **Sunton/Guition JC3248W535C** (ESP32-S3, 3,5" IPS
320x480, QSPI-Controller AXS15231B mit kapazitivem Touch, 8 MB PSRAM,
16 MB Flash) -- dasselbe Board wie im Projekt `kangoo-display`.

Was am UART-Anschluss des Boards ankommt, wird als VT100/ANSI-Terminal mit
80x24 Zeichen dargestellt. Antworten des Terminals (Geraetekennung,
Cursorposition) gehen auf demselben UART zurueck. Bedient wird ueber die
USB-Konsole; Antippen des Displays zeigt eine Info-Seite.

## Anschluss

| Funktion          | GPIO | Hinweis                                   |
|-------------------|-----:|-------------------------------------------|
| Terminal UART RX  |   44 | Daten von der Gegenstelle (deren TX)      |
| Terminal UART TX  |   43 | Antworten an die Gegenstelle (deren RX)   |
| GND               |    - | gemeinsame Masse                          |

Pegel 3,3 V. Eine Gegenstelle mit RS-232-Pegeln (+-12 V) braucht einen
Pegelwandler (MAX3232 o.ae.); 5-V-TTL braucht einen Spannungsteiler oder
Pegelwandler am RX-Eingang.

### UART-Anschluss

GPIO44/43 sind U0RXD/U0TXD des ESP32-S3 und liegen nach den
Community-Angaben zum Board auf dem 4-poligen UART-Stecker. **Am Board noch
nicht nachgemessen** (TODO). Die Pins lassen sich in `platformio.ini`
ueberschreiben:

```
build_flags =
    -D BOARD_ESP32S3_JC3248W535C
    -D VT_UART_RX_PIN=17
    -D VT_UART_TX_PIN=18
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
reset                   # Terminal zuruecksetzen (wie ESC c)
test                    # Testbild: Farben, Attribute, Linien, Umlaute
senden ls -l            # Text + CR an die Gegenstelle senden
tastatur                # Tastatur an die Gegenstelle, Strg-] beendet
mitlesen an             # empfangene Bytes lesbar auf der Konsole zeigen
seite                   # Display: Info-Seite <-> Terminal
neustart                # ESP32 neu starten
```

Baudrate, Format, Zeilenzahl, UTF-8 und Helligkeit liegen im NVS und
ueberstehen einen Neustart. Vorgabe: 115200 8N1, 80x24, UTF-8 an.

Mit `tastatur` wird das Board zum vollstaendigen Terminal: die Tastatur des
Rechners geht an die Gegenstelle, das Display zeigt deren Ausgabe.

Antippen des Displays oder die BOOT-Taste wechselt zwischen Terminal und
Info-Seite (Firmware-Stand, Board, Einstellungen, USB-Zustand, Zaehler,
Pinbelegung). Der Empfang laeuft dabei weiter.

## Was das Terminal kann

- Steuerzeichen: BEL (gelber Rahmen), BS, HT, LF/VT/FF, CR, SO/SI, CAN/SUB
- ESC: 7/8 (Cursor sichern), D/E/M (Index), H (Tab setzen), c (Reset),
  Z (Kennung), `#8` (Testbild E), `(`/`)` Zeichensatz G0/G1 (ASCII, UK,
  DEC-Grafik fuer Linien)
- CSI: Cursor A B C D E F G H f d e a \`, Loeschen J K X, Einfuegen/Loeschen
  @ P L M, Rollen S T, Rollbereich r, Tabs I Z g, REP b, s/u, SGR m,
  DSR n (Status, Cursorposition), DA c, DA2 `>c`, DECREQTPARM x, DECSTR
- Modi: Einfuegen (4), LNM (20), `?5` Bild invers, `?6` Ursprung,
  `?7` Zeilenumbruch, `?25` Cursor, `?47`/`?1047`/`?1049` Zweitbild
  (vim, less, top)
- Farben: 8 + 8 helle, 256 Farben und RGB werden auf die 16 abgebildet;
  fett und blinkend erscheinen hell, halbhell dunkler
- Zeichen: UTF-8 (oder Latin-1) wird auf den eingebauten 5x7-Font (CP437)
  abgebildet: Umlaute, ss, Rahmen- und Blockzeichen; Unbekanntes wird `?`
- OSC/DCS (z.B. Fenstertitel) werden ueberlesen

Nicht unterstuetzte Sequenzen zaehlt `info` mit der zuletzt gesehenen.
Auf dem Gegenrechner passt `TERM=vt100` (oder `xterm` fuer Farben) mit
`stty rows 24 cols 80`.

## Umfang

Die Firmware benutzt kein WLAN; deshalb gibt es weder OTA-Update noch
Weboberflaeche noch JSON-API. Geflasht wird per USB.

Sie haengt nicht an der gemeinsamen Bibliothek unter
`~/bin/claude/esp/global` und baut deshalb auch ausserhalb dieser
Arbeitsumgebung mit einer normalen PlatformIO-Installation.

## Bauen und flashen

```
pio run -e jc3248w535c                 # uebersetzen
pio run -e jc3248w535c -t upload       # per USB flashen
pio device monitor -b 115200           # Konsole
test/host/run.sh                       # Host-Test des Terminalmodells (g++)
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
| `src/vt100.{h,cpp}`     | Terminalmodell und Parser, Arduino-frei            |
| `src/anzeige.cpp`       | Zeichnen in den PSRAM-Framebuffer, Cursor, Klingel |
| `src/uart_term.cpp`     | UART1 mit 16-KB-Empfangspuffer, Fehlerzaehler      |
| `src/konsole.cpp`       | USB-Konsole, Testbild, Tastatur-Modus              |
| `src/touch.cpp`         | Antippen (AXS15231B-Touch) und BOOT-Taste          |
| `src/info.cpp`          | Inhalt von `info` und der Info-Seite               |
| `src/einstellungen.cpp` | Einstellungen im NVS                               |
| `test/host/`            | Host-Test `vt100_test.cpp`, Aufruf `run.sh`        |

Darstellung: 80 Spalten zu 6 px = 480 px; die Zeilenhoehe ist 320 px
geteilt durch die Zeilenzahl (24 Zeilen: 13 px, 40 Zeilen: 8 px). Rahmen-
und Blockzeichen werden bis an den Zellenrand gezogen, damit Linien
durchgehen. Das Bild wird hoechstens alle 25 ms uebertragen; nur geaenderte
Zeilen werden neu gezeichnet.

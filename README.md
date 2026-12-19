# ESP-Terminal

VT100-Terminal auf dem **Sunton/Guition JC3248W535C** (ESP32-S3, 3,5" IPS
320x480, QSPI-Controller AXS15231B mit kapazitivem Touch, 8 MB PSRAM,
16 MB Flash) -- dasselbe Board wie im Projekt `kangoo-display`.

Was am UART-Anschluss des Boards ankommt, wird als VT100/ANSI-Terminal mit
80x24 Zeichen dargestellt -- oder, umschaltbar, als eines der aelteren
Terminals Glass-TTY, DEC VT52, ADM-3A oder Hazeltine 1500. Antworten des Terminals (Geraetekennung,
Cursorposition) gehen auf demselben UART zurueck. Statt des UART kann eine
**Telnet-Verbindung ueber WLAN** die Quelle sein (Server und Port auf der
Startseite der Weboberflaeche oder an der Konsole). Bedient wird ueber die
USB-Konsole oder die Weboberflaeche (`http://esp-terminal.local`); per
Wischen zeigt das Display eine Info-Seite, einen QR-Code zum WLAN und eine
Zeichnung der Rueckseite mit allen Steckern. Eingeben laesst sich ueber
eine Bluetooth-LE-Tastatur, die Tastatur des USB-Rechners oder ein
Formular der Weboberflaeche. Neue Firmware kommt per OTA oder im Browser.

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

Dieselbe Zeichnung zeigt das Display als letzte Wischseite. Lage und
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

### Spannungen

Abgelesen aus dem Herstellerschaltplan JC3248W535 V1.0 (als Bilder im
Repository github.com/NorthernMan54/JC3248W535EN, `docs/Power_schematic.jpg`
und `docs/ESP32_schematic.jpg`) und dem ESP32-S3-Datenblatt v2.2; am Board
nicht nachgemessen.

- Alle GPIOs (P1 RX/TX, P2, P3/P4, microSD) haben 3,3-V-Pegel und sind
  NICHT 5-V-fest: Eingangsspannung hoechstens VDD + 0,3 V = 3,6 V
  (Datenblatt). Ausgangsstrom je Pin typisch 40 mA (high) bzw. 28 mA (low).
- P1 RX (GPIO44) und TX (GPIO43) gehen ueber je 100 Ohm direkt an den
  ESP32-S3, ohne Pegelwandler. Eine RS-232-Gegenstelle (+-12 V) oder ein
  5-V-UART braucht einen Pegelwandler.
- P1 +5V ist Ein- UND Ausgang: ueber einen P-MOSFET (AO3401, Verpolschutz)
  am 5-V-Netz, mit TVS-Diode SMBJ6.0CA (leitet ab etwa 6 V). Hoechstens
  5 V anlegen. Bei USB-Versorgung liegen dort etwa 5 V minus Diodenabfall.
- USB-C: VBUS ueber Schottky-Diode 1N5819W auf das 5-V-Netz.
- P3 und P4 (QWIIC-Form, 1,0 mm) fuehren GND, 3,3 V, IO17 und IO18 - als
  I2C gedacht, aber normale GPIOs; Pull-ups sind nicht eingezeichnet.
- P2: acht GPIOs direkt am Modul, kein Versorgungspin. IO5 traegt immer
  die Akkuspannung ueber den Teiler 33k/100k (4,2 V Akku = 3,16 V an IO5).
- P5 Akku: 1S-LiPo (3,7 V, Ladeschluss 4,2 V). Lade-/Boost-IC laut
  Pinbelegung und Forum ein IP5306 (nicht beschriftet); er liefert die
  5-V-Schiene, aus der ein Abwaertswandler 3,3 V macht.
- P6 Lautsprecher: Verstaerker mit Brueckenausgang (BTL, laut Pinbelegung
  NS4168, nicht beschriftet) an etwa 5 V; keiner der beiden Pole liegt an
  GND. Leistung und Mindestimpedanz: nicht gefunden.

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
GPIO44 (U0RXD) und GPIO43 (U0TXD) ueber je 100 Ohm anliegen, zeigt der
Herstellerschaltplan (dort heisst der Stecker P3, Netze RXD2/TXD2; siehe
"Spannungen"); am Board ist es **noch nicht nachgemessen** (TODO). Die Pins lassen sich in `platformio.ini` ueberschreiben, fuer P3/P4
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
mitlesen an             # empfangene Bytes lesbar auf der Konsole zeigen
bt                      # BLE-Tastatur: Zustand, Kopplungen, Belegung
bt koppeln              # 60 s Kopplungsmodus fuer eine neue BLE-Tastatur
bt vergessen            # alle gekoppelten Tastaturen loeschen
bt layout us            # Tastenbelegung de (Vorgabe) oder us
bt roh an               # Tastenberichte roh auf der Konsole (Fehlersuche)
wifi                    # WLAN-Menue: Scan + Eingabe, WPS, vergessen, Hotspot
wifi Gast geheim123     # weiteres Netz in einer Zeile (-h davor = Hauptnetz)
netze                   # gespeicherte weitere Netze (ohne Passwoerter)
netzweg 2               # weiteres Netz Nr. 2 loeschen
coredump                # Absturzbericht vom letzten Lauf
coredumpweg             # Absturzbericht loeschen
einst                   # alle Einstellungen (wie die Display-Seite)
einst handshake xon     # XON/XOFF; ebenso: echo an, enter crlf, lf crlf, bs bs
einst baud              # ohne Wert: naechster Wert
seite                   # Display: naechste Seite (Terminal, Info, Einst., WLAN, Stecker)
seite einst             # Display: Einstellungsseite
seite wlan              # Display: QR-Code zum WLAN, IP und Namen
seite stecker           # Display: Rueckseite mit allen Steckern
neustart                # ESP32 neu starten
```

Alle Einstellungen (auch Telnet-Ziel und Emulation) liegen im NVS und
ueberstehen einen Neustart. Ein ungueltiger gespeicherter Wert (z.B.
Baudrate ausserhalb 300..2000000) faellt beim Start auf die Vorgabe
zurueck. Vorgabe: VT100, 115200 8N1, 80x24, UTF-8 an, Handshake aus, Echo aus, Enter = CR,
Ruecktaste = DEL.

| Einstellung   | Werte                                  | Wirkung                                    |
|---------------|----------------------------------------|--------------------------------------------|
| Emulation     | tty vt52 adm3a hz1500 vt100            | Terminal wird zurueckgesetzt (wie ESC c)   |
| Baudrate      | 300 ... 921600                         | UART wird sofort neu geoeffnet             |
| Datenformat   | 8N1 8N2 8E1 8O1 7N1 7E1 7O1 7E2        | ebenso                                     |
| Handshake     | aus, XON/XOFF                          | beide Richtungen, siehe unten              |
| Lokales Echo  | aus, an                                | Eingetipptes erscheint auch selbst         |
| Enter sendet  | CR, CR+LF                              | Tastatur, `senden`, Web                    |
| LF im Empfang | nur LF, wie CR+LF                      | fuer Gegenstellen, die nur LF schicken     |
| Ruecktaste    | DEL (7F), BS (08)                      | Strg+Ruecktaste sendet das andere          |
| Zeichensatz   | UTF-8, Latin-1                         | Empfang und Umlaute der Tastatur           |
| Tastatur      | deutsch, US                            | Belegung der BLE-Tastatur                  |
| Zeilen        | 10 12 16 20 24 25 30 32 36 40          | Zeilenhoehe 320 px / Zeilenzahl            |
| Helligkeit    | 10 ... 100 %                           | Beleuchtung                                |

XON/XOFF: empfangene XON/XOFF-Zeichen werden nicht angezeigt; nach XOFF
haelt das Board seine Ausgabe an (bis 2 KB Zwischenpuffer, Ueberschuss
wird gezaehlt) und zeigt "Gegenstelle: XOFF". Ist der eigene 16-KB-
Empfangspuffer zu drei Vierteln voll, schickt es selbst XOFF, unter einem
Viertel wieder XON. Hardware-Handshake (RTS/CTS) gibt es nicht: P1 hat
nur RX und TX.

Mit `tastatur` wird das Board zum vollstaendigen Terminal: die Tastatur des
Rechners geht an die Gegenstelle, das Display zeigt deren Ausgabe.

## Telnet

Ziel und Port stellt man auf der Startseite der Weboberflaeche ein
(Abschnitt *Telnet*: Server als IP-Adresse oder Name, Port, "automatisch
verbinden", Knoepfe *Speichern und verbinden*, *Nur speichern*, *Trennen*;
Zugang und Formular-Token wie bei den anderen Formularen) oder an der
Konsole mit `telnet <host> [port]`. Das WLAN dafuer ist das aus dem
Abschnitt "WLAN, Weboberflaeche und OTA".

**Telnet.** Steht die Verbindung, ist sie die Quelle des Terminals: Daten
vom Server erscheinen auf dem Display, BLE-Tastatur, `tastatur`, `senden`, das
Web-Formular und die Antworten des Terminals (Geraetekennung, Cursorposition) gehen an den
Server; was waehrenddessen am UART ankommt, wird verworfen und bei `info`
gezaehlt. Nach `trennen` (oder wenn der Server beendet) ist wieder der UART
die Quelle; Meldungen wie `[Telnet: verbunden mit ...]` stehen im Terminal.
Protokoll nach RFC 854: das Board meldet den Terminaltyp der Emulation
(TERMINAL-TYPE, z.B. `VT100`, `VT52`, `ADM3A`, `H1500`, `DUMB` -- der Server
setzt daraus `TERM`) und die Groesse (NAWS, z.B. 80x24, nach `zeilen`
sofort neu). Echo und "Suppress Go-Ahead" uebernimmt der Server; echot er
nicht, zeigt das Terminal die getippten Zeichen selbst an (zusaetzlich zur
Einstellung "Lokales Echo"). Andere Optionen
werden abgelehnt. Der Verbindungsaufbau (Namensaufloesung und TCP, hoechstens
5 s) laeuft im Hintergrund, die Anzeige steht dabei nicht. Mit
"automatisch" verbindet das Board nach dem Start und nach einem Abbruch
selbst neu (Wartezeit 5 s, dann verdoppelt bis 2 min); `trennen` pausiert
das bis zum naechsten Verbinden. Telnet ist unverschluesselt -- fuer
Geraete im eigenen Netz (Router, Mailboxen, Konsolenserver, `telnetd`).

Ausprobieren ohne eigenen Server, z.B. auf einem Linux-Rechner:
`socat TCP-LISTEN:2323,reuseaddr,fork EXEC:"bash -li",pty,stderr,setsid,sigint,sane`
und am Board `telnet <rechner-ip> 2323`.

## Display

Auf dem Display gibt es fuenf Seiten: Terminal, Info (Firmware-Stand,
Board, Einstellungen, WLAN mit IP, mDNS- und DNS-Namen, USB-Zustand,
Zaehler, Pinbelegung), Einstellungen (je Zeile `<` Wert `>`, Tippen
aendert und speichert sofort), WLAN (QR-Code zum Verbinden mit dem Netz des
Geraets bzw. seinem Hotspot, daneben IP und Namen) und Stecker
(Rueckseite mit allen Anschluessen, siehe oben). Wischen nach links zeigt
die naechste, nach rechts die vorige Seite; die BOOT-Taste schaltet weiter.
Antippen springt vom Terminal zur Info-Seite und von jeder anderen Seite
zurueck zum Terminal; auf der Info-Seite startet der Knopf "Tastatur
koppeln" stattdessen die Kopplung. Der Empfang laeuft dabei weiter.

Zurueckblaettern: Zeilen, die oben aus dem Terminalbild rollen, bleiben
im Verlauf (4000 Zeilen im PSRAM). Im Terminal blaettert Wischen nach
unten eine halbe Seite zurueck, nach oben wieder vor; an der
Bluetooth-Tastatur dasselbe mit Umschalt+Bild auf/ab. Oben rechts steht
dann z.B. "Verlauf -12/530". Jedes empfangene Zeichen, jede gesendete
Taste und Antippen springen zurueck ans Ende. Was im Zweitbild (vim, less)
oder in einem Rollbereich unterhalb der ersten Zeile rollt, kommt nicht in
den Verlauf; `ESC [3J` (z.B. `clear`) loescht ihn.

### Bluetooth-Tastatur

Der ESP32-S3 kann nur **Bluetooth LE**, kein klassisches Bluetooth. Es
passen also nur Tastaturen mit "Bluetooth Low Energy" (HID over GATT,
meist als "Bluetooth 4.0+ LE" oder "BLE" angegeben); viele aktuelle
Tastaturen koennen beides. Reine BT-3.0-Tastaturen lassen sich nicht
koppeln.

Koppeln:

1. Auf dem Display zur Info-Seite wischen und den Knopf "Tastatur koppeln"
   antippen (oder an der USB-Konsole `bt koppeln`). Das Board sucht 60 s.
2. Die Tastatur in den Kopplungsmodus bringen (meist eine Bluetooth- oder
   Kanaltaste lange druecken, bis die LED blinkt).
3. Zeigt die Info-Seite einen PIN, ihn auf der Tastatur tippen und Enter
   druecken. Tastaturen ohne PIN-Abfrage koppeln ohne.

Die Kopplung bleibt gespeichert (bis zu drei Tastaturen); nach einem
Neustart oder wenn die Tastatur aufwacht, verbindet sie sich von selbst.
`bt vergessen` loescht alle Kopplungen.

Das Board nimmt neue Tastaturen nur im Kopplungsmodus an. Ausserhalb davon
trennt es jede Gegenstelle, die nicht gekoppelt ist, noch vor der
Verschluesselung -- eine fremde Tastatur koennte sonst Befehle in die
angeschlossene Shell tippen. Ohne Kopplung bleibt der Funk aus.

Was die Tastatur sendet (wie xterm):

| Taste                    | Folge                                      |
|--------------------------|--------------------------------------------|
| Enter / Ruecktaste / Tab | CR (CR LF bei LNM) / DEL (0x7F) / HT       |
| Umschalt+Tab             | `ESC [ Z`                                  |
| Pfeile, Pos1, Ende       | `ESC [ A` .. (`ESC O A` nach `ESC [?1h`)   |
| Einfg, Entf, Bild auf/ab | `ESC [ 2~`, `3~`, `5~`, `6~`               |
| Umschalt+Bild auf/ab     | nichts: blaettert im Verlauf (lokal)       |
| F1..F4, F5..F12          | `ESC O P`..`S`, `ESC [ 15~`..`24~`         |
| Strg+Buchstabe           | 0x01..0x1A; Strg+Leertaste = NUL           |
| Alt+Taste                | ESC vor dem Zeichen                        |
| Ziffernblock             | Ziffern; `ESC O p`.. nach `ESC =`          |

Pfeile und Funktionstasten mit Umschalt/Alt/Strg senden die xterm-Form
(`ESC [ 1;5A` fuer Strg+Hoch). Umlaute und AltGr-Zeichen (`@ { [ ] } \ ~ |
EUR`) gehen als UTF-8, mit `utf8 aus` als Latin-1. Die Tastatur
wiederholt eine gehaltene Taste nach 500 ms alle 33 ms. Feststell- und
Num-Taste schalten am Board um und setzen die LEDs der Tastatur, soweit
sie das anbietet. Die Tastatur muss das Boot-Protokoll oder 8-Byte-
Berichte liefern (die Regel); `bt roh an` zeigt, was ankommt.

## Emulationen

In historischer Reihenfolge; Auswahl mit `emulation <name>` (oder
`einst emulation <name>`) an der USB-Konsole oder auf der
Einstellungsseite des Displays, die Wahl wird gespeichert. Alle teilen Bildspeicher,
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

Die BLE-Tastatur sendet bei jeder Emulation deren Cursortasten: VT52
`ESC A..D`, Pos1 `ESC H`, F1..F4 `ESC P..S`; ADM-3A ^K ^J ^L ^H, Pos1 ^^;
Hazeltine ~^L ~^K ^P ^H, Pos1 ~^R; beim Glass-TTY senden Bewegungs- und
F-Tasten nichts. Entf sendet dort DEL, Ende/Einfg/Bild auf/ab nichts.
Per Telnet meldet das Board den passenden Terminaltyp (siehe "Telnet").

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
  Zeile begrenzt), Tabs I Z g, REP b, s/u, SGR m,
  DSR n (Status, Cursorposition), DA c, DA2 `>c`, DECREQTPARM x, DECSTR
- Modi: Einfuegen (4), LNM (20), `?1` Cursortasten, `ESC =`/`ESC >`
  Ziffernblock (beide fuer die BLE-Tastatur), `?5` Bild invers, `?6` Ursprung,
  `?7` Zeilenumbruch, `?25` Cursor, `?47`/`?1047`/`?1049` Zweitbild
  (vim, less, top)
- Farben: 8 + 8 helle, 256 Farben und RGB werden auf die 16 abgebildet
  (Schreibweise mit `;` wie bei xterm und mit `:`, auch `38:2::r:g:b`);
  fett und blinkend erscheinen hell, halbhell dunkler
- Zeichen: UTF-8 (oder Latin-1) wird auf den eingebauten 5x7-Font (CP437)
  abgebildet: Umlaute, ss, Rahmen- und Blockzeichen; Unbekanntes und
  ungueltiges UTF-8 (ueberlange Folgen, Surrogate, > U+10FFFF) wird `?`
- OSC/DCS (z.B. Fenstertitel) werden ueberlesen
- Verlauf: 4000 Zeilen zum Zurueckblaettern, `ESC [3J` loescht ihn

Nicht unterstuetzte Sequenzen zaehlt `info` mit der zuletzt gesehenen
(nicht druckbare Bytes darin als `?`). Fehlt das PSRAM, bleibt das
Display aus; Terminal und Konsole laufen weiter.
Auf dem Gegenrechner passt `TERM=vt100` (oder `xterm` fuer Farben) mit
`stty rows 24 cols 80`.

## WLAN, Weboberflaeche und OTA

WLAN-Zugangsdaten stehen nicht in der Firmware. Es gibt drei Wege ins Netz:

- USB-Konsole: `wifi` sucht Netze, zeigt sie nummeriert und fragt Netz und
  Passwort ab (das Passwort erscheint als `*`).
- Eigener Hotspot `esp-terminal-XXXX` mit Captive Portal: ohne Zugangsdaten
  sofort, sonst nach einer Minute ohne Verbindung. Das Handy zeigt die
  Einrichtungsseite `/wifi` von selbst.
- WPS: `wifi`, Punkt 2, oder der Knopf auf `/wifi`, dann die WPS-Taste am
  Router.

Neben dem Hauptnetz lassen sich bis zu fuenf weitere Accesspoints
speichern (`/wifi`, `wifi <Netz> <Passwort>`). Verbunden wird mit dem
staerksten bekannten Netz.

Seiten (Zugang: im verbundenen WLAN offen; ueber den Hotspot offen, solange
nichts eingerichtet ist, sonst Benutzer `admin` und das Web-Passwort):

| Pfad              | Inhalt                                                 |
|-------------------|--------------------------------------------------------|
| `/`               | Zustand, Telnet-Ziel/Verbinden, Formular "Text senden" |
| `/telnet`         | POST: Telnet-Ziel speichern, verbinden, trennen        |
| `/info`           | Beschreibung, Geraetedaten, Pinbelegung, Systemwerte   |
| `/bildschirm`     | aktueller Terminalinhalt (`/bildschirm.txt` als Text)  |
| `/wifi`           | WLAN einrichten, Scan, WPS, weitere Accesspoints       |
| `/update`         | Firmware im Browser hochladen (immer mit Passwort)     |
| `/ringlog`        | Betriebsmeldungen seit dem Start (`/api/log` als JSON) |
| `/api/v1/state`   | JSON: Werte, Aktionen, Pinbelegung                     |
| `/api/v1/do`      | POST: senden, reset, koppeln, hotspot, wps, neustart   |

OTA: `pio.sh run -e jc3248w535c_ota -t upload` an `esp-terminal.local`,
Port 3232, mit Passwort. Der erste Flash geht immer per USB; erst die
Firmware ab 0.4.0 bringt WLAN und OTA mit.

Bluetooth LE dient nur der Tastatur; das Board ist dabei die Zentrale und
wirbt nicht selbst. WLAN und BLE teilen sich das Funkteil des ESP32-S3.

## Bauen und flashen

Die Firmware baut nur mit der gemeinsamen Bibliothek `global` (WLAN, OTA,
Web, API, Konsole) und deren Build-Skripten aus dem Repository
github.com/JoergOstertag/esp. `platformio.ini` bindet sie ueber
`${sysenv.HOME}/git/esp/global` ein: der Klon von `esp` muss unter
`~/git/esp` liegen. Unter Windows ist `~/git` (Cygwin-Home) dafuer eine
Junction auf `C:\git`, damit auch das Windows-Python von pio ihr folgt. `emb_inject_secrets.py` setzt beim Bauen das OTA-, Web- und
API-Passwort aus `~/bin/config/esp-flash/` ein (in
`.pio/build/*/esp_terminal_secrets.h`, nie im Repository); fehlt eines, ist
der jeweilige Weg gesperrt.

```
pio.sh run -e jc3248w535c                  # uebersetzen
flash.sh -e jc3248w535c                    # per USB flashen (prueft den Port)
flash.sh -e jc3248w535c_p3                 # Terminal an P3/P4 (RS232-Adapter)
pio.sh run -e jc3248w535c_ota -t upload    # per OTA flashen
pio.sh device monitor -b 115200            # Konsole
test/host/run.sh                           # Host-Tests: Terminal, Emulationen, Tasten, Telnet, SVGs
test/host/run.sh --svg                     # doc/stecker.svg neu erzeugen
python3 tools/rs232_zeichnungen.py         # doc/rs232/*.svg neu erzeugen
```

`pio.sh` setzt `PLATFORMIO_CORE_DIR`; `flash.sh` prueft vorher, welches
Projekt am Port haengt (Kennung in `tools/project_id.conf`). Unter Windows
laeuft `test/host/run.sh` in Cygwin oder Git Bash mit g++.

Plattform `espressif32@6.12.0` (Arduino-Kern 2.0.17),
`GFX Library for Arduino` exakt 1.6.0 (neuere Fassungen initialisieren
AXS15231B-Panels fehlerhaft, Arduino_GFX Issue 803), `NimBLE-Arduino` 2.6.0,
`QRCode` 0.0.1 (ricmoo).

## Aufbau

| Datei                   | Inhalt                                             |
|-------------------------|----------------------------------------------------|
| `src/vt100.{h,cpp}`     | Terminalmodell, Parser, Verlauf; Arduino-frei      |
| `src/emulationen.cpp`   | TTY, VT52, ADM-3A, Hazeltine 1500, Arduino-frei    |
| `src/telnet.{h,cpp}`    | Telnet-Protokoll (IAC, Optionen), Arduino-frei     |
| `src/telnet_client.cpp` | Telnet-Verbindung (TCP), Quelle umschalten         |
| `src/anzeige.cpp`       | Zeichnen in den PSRAM-Framebuffer, Cursor, Klingel |
| `src/uart_term.cpp`     | UART1 mit 16-KB-Empfangspuffer, Fehlerzaehler      |
| `src/konfig.cpp`        | Einstellungsliste fuer Display und Konsole (+Emu.) |
| `src/konsole.cpp`       | USB-Konsole, WLAN-Menue, Testbild, Tastatur-Modus  |
| `src/net.cpp`           | WLAN, Hotspot, WPS, mDNS, Reverse-DNS, OTA         |
| `src/web.cpp`           | Weboberflaeche, /update, JSON-API /api/v1          |
| `src/bt_tastatur.cpp`   | BLE-Tastatur: Suchen, Koppeln, Berichte (NimBLE)   |
| `src/tasten.{h,cpp}`    | HID-Tastencode -> Folge je Emulation, DE/US        |
| `src/touch.cpp`         | Tippen, Wischen in 4 Richtungen, BOOT-Taste        |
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

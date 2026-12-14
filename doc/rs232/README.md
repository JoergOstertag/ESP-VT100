# RS232-Adapter fuer ESP-VT100

Der ESP32-S3 des JC3248W535C arbeitet mit **3,3-V-Pegeln**. Eine echte
serielle Schnittstelle (PC, alter Rechner, Router-Konsole, Messgeraet)
arbeitet mit **RS232-Pegeln** von etwa +-5 bis +-12 V, negativ fuer "1".
Direkt verbunden zerstoert RS232 den Eingang des ESP32, und der ESP32 wird
von der Gegenstelle nicht verstanden. Dazwischen gehoert ein
Pegelwandler -- hier der MAX3232, der ab 3,0 V Versorgung arbeitet und sich
die +-5,5 V selbst erzeugt (Ladungspumpe).

> **Noch nicht aufgebaut und nicht am Geraet geprueft.** Die Schaltung
> folgt dem TI-Datenblatt des MAX3232; die Firmware-Umgebung
> `jc3248w535c_p3` ist nur im Host-Test geprueft (siehe `TODO.txt`).

Zwei Wege:

| Weg | Aufwand | Wann |
|-----|---------|------|
| A: Fertigmodul "MAX3232 RS232 <-> TTL" mit D-Sub-Buchse | 4 Adern anloeten | schnell, billig |
| B: Selbstbau auf Lochraster | ca. 1 h Loeten | wenn Handshake-Leitungen gebraucht werden oder ein Gehaeuse geplant ist |

Beide werden an **P3 oder P4** des Boards angeschlossen (GND, 3V3, IO17,
IO18), nicht an P1: P1 fuehrt nur **+5 V**, kein 3,3 V. Ein MAX3232 an
5 V liefert auf seinem TTL-Ausgang 5 V -- zu viel fuer den 3,3-V-Eingang
IO17.

## Firmware

Die Umgebung `jc3248w535c_p3` legt das Terminal auf IO17 (RX) und IO18
(TX):

```
pio run -e jc3248w535c_p3 -t upload
```

Die Startmeldung und `info` zeigen danach `RX GPIO17, TX GPIO18`; die
Steckerseite auf dem Display schreibt "Terminal: RX IO17 TX IO18".
Baudrate und Format wie gewohnt mit `baud` und `format` an der
USB-Konsole (Vorgabe 115200 8N1).

## Weg A: Fertigmodul

![Verdrahtung mit Fertigmodul](verdrahtung.svg)

**Teile**
- MAX3232-Modul mit D-Sub-9-Buchse ("RS232 to TTL", 3,3 V tauglich).
  Module mit dem alten **MAX232** (ohne "3") laufen nur an 5 V -- nicht
  verwenden. SP3232 statt MAX3232 ist gleichwertig.
- 4-adriges Kabel mit dem Stecker fuer P3/P4 (Steckertyp und Rastermass
  vor dem Bestellen am Board nachmessen).

**Pins am Modul bestimmen.** Die Beschriftung TXD/RXD auf der TTL-Seite
ist bei diesen Modulen nicht einheitlich (mal aus Sicht des Moduls, mal
aus Sicht des Mikrocontrollers). Deshalb mit dem Durchgangspruefer vom
TTL-Pin zum IC messen:

| TTL-Pin fuehrt zu MAX3232-Pin | ist der              | wird verbunden mit |
|-------------------------------|----------------------|--------------------|
| 11 (T1IN) oder 10 (T2IN)      | TTL-Eingang          | IO18 (TX des ESP)  |
| 12 (R1OUT) oder 9 (R2OUT)     | TTL-Ausgang          | IO17 (RX des ESP)  |

**Verdrahtung**

| Board P3/P4 | Modul        |
|-------------|--------------|
| GND         | GND          |
| 3V3         | VCC          |
| IO17        | TTL-Ausgang  |
| IO18        | TTL-Eingang  |

Dann weiter mit **Inbetriebnahme** unten.

## Weg B: Selbstbau

![Schaltplan](schaltplan.svg)

(PNG-Fassungen zum Ausdrucken: `schaltplan.png`, `verdrahtung.png`.)

### Stueckliste

| Teil | Anzahl | Wert / Typ | Hinweis |
|------|-------:|------------|---------|
| U1   | 1 | MAX3232 im DIP-16 (z.B. MAX3232CPE+) | NICHT MAX232; MAX3232E oder SP3232 gehen auch |
| -    | 1 | IC-Fassung DIP-16 | |
| C1-C5 | 5 | 100 nF Keramik, ab 16 V | laut TI-Datenblatt fuer VCC = 3,3 V |
| X1   | 1 | D-Sub 9 **Buchse** (female) | Loetkelch oder Platinenmontage |
| J1   | 1 | 4-adriges Kabel mit Stecker fuer P3/P4 | Steckertyp am Board nachmessen |
| -    | 1 | Lochrasterplatine, ca. 40 x 30 mm | |
| -    | - | Schaltdraht, optional Gehaeuse | |

### Verbindungsliste

Zum Abhaken beim Loeten (U1-n = Pin n des MAX3232, Pin 1 an der Kerbe):

| von | ueber | nach | Zweck |
|-----|-------|------|-------|
| U1-1 | C1 | U1-3 | Ladungspumpe |
| U1-4 | C2 | U1-5 | Ladungspumpe |
| U1-2 | C3 | GND | V+ (+5,5 V); C3 darf auch an +3V3 |
| U1-6 | C4 | GND | V- (-5,5 V) |
| U1-16 | - | +3V3 | Versorgung |
| U1-16 | C5 | U1-15 | Abblockung, direkt am IC |
| U1-15 | - | GND | |
| U1-14 (T1OUT) | - | X1-2 | Daten zur Gegenstelle |
| U1-13 (R1IN) | - | X1-3 | Daten von der Gegenstelle |
| U1-12 (R1OUT) | - | J1 IO17 | zum ESP32 (RX) |
| U1-11 (T1IN) | - | J1 IO18 | vom ESP32 (TX) |
| U1-10 (T2IN) | - | GND | T2OUT dauerhaft "aktiv" |
| U1-7 (T2OUT) | - | X1-1, X1-6, X1-8 | DCD, DSR, CTS aktiv |
| X1-5 | - | GND | Signalmasse |
| J1 GND | - | GND | |
| J1 3V3 | - | +3V3 | |
| U1-8, U1-9, X1-4, X1-7, X1-9 | - | frei | |

### Aufbau

1. Fassung einloeten, Pin 1 (Kerbe) auf der Platine markieren.
2. C1 bis C5 **so nah wie moeglich** an die Fassung (kurze Leitungen an
   der Ladungspumpe, wie im TI-Datenblatt gefordert).
3. Verbindungen nach der Liste oben ziehen, jede abhaken.
4. Sichtpruefung auf Loetbruecken; mit dem Durchgangspruefer: **keine**
   Verbindung zwischen +3V3 und GND.

## Inbetriebnahme

Gilt fuer beide Wege. Messungen gegen GND, Board per USB versorgt.

1. **Ohne IC** (nur Weg B): Kabel an P3, Board einschalten. An der Fassung
   Pin 16 gegen Pin 15: 3,3 V. Board ausschalten, IC einsetzen.
2. **Ladungspumpe** (nur Weg B): U1-2 etwa +5 bis +6 V, U1-6 etwa -5 bis
   -6 V. Fehlt eine davon: C1/C2 und deren Loetstellen pruefen.
3. **Ruhepegel an X1:** Pin 2 negativ (etwa -5 V, "Ruhe" = Mark), bei Weg B
   Pin 1, 6 und 8 positiv (etwa +5 V).
4. **Schleifentest:** X1-2 mit X1-3 bruecken (Draht in die Buchse), an der
   USB-Konsole `senden hallo` eingeben. "hallo" erscheint auf dem
   Display, `info` zeigt "UART-Fehler: Ueberlauf 0, Rahmen 0, ...".
   Erscheint nichts: bei Weg A sind TTL-Eingang und -Ausgang vertauscht.
5. **Gegenstelle:** Bruecke entfernen, mit einem **1:1-Kabel**
   (Verlaengerung Stecker-Buchse) an den PC oder einen USB-RS232-Adapter.
   Terminalprogramm dort auf 115200 8N1, **ohne** Flusssteuerung. Was am
   PC getippt wird, erscheint auf dem Display; mit `tastatur` an der
   USB-Konsole geht es auch zurueck.

## Warum so belegt

- **DCE-Belegung (wie ein Modem):** X1-2 sendet, X1-3 empfaengt. Ein PC
  und jeder USB-RS232-Adapter sind DTE (Stecker, Pin 3 sendet) und passen
  damit ohne Nullmodem. Soll der Adapter an ein Geraet, das selbst DCE
  ist (Modem, manche Messgeraete), braucht es ein Nullmodemkabel.
- **Handshake:** Die Firmware hat keine Flusssteuerung. Damit
  Gegenstellen, die auf CTS/DSR/DCD warten, trotzdem senden, treibt der
  zweite Sender (T2IN an GND, also T2OUT positiv) diese drei Leitungen
  dauerhaft auf "aktiv". RTS und DTR der Gegenstelle werden ignoriert.
  Der Empfangspuffer der Firmware ist 16 KB gross.
- **3,3 V statt 5 V:** siehe oben -- der TTL-Ausgang folgt der
  Versorgung.

## Fehlersuche

| Befund | Ursache |
|--------|---------|
| Kein Text im Schleifentest, X1-2 nicht negativ | keine Versorgung, IC falsch herum, Ladungspumpe (C1/C2) |
| X1-2 negativ, aber kein Text | TTL-Ein-/Ausgang vertauscht, falsche Firmware-Umgebung (`info` zeigt die Pins) |
| Zeichensalat | Baudrate/Format an beiden Seiten vergleichen (`baud`, `format`) |
| `info`: Rahmen-Fehler steigen | Baudrate falsch oder fehlende Masseverbindung X1-5 |
| Gegenstelle sendet nicht | sie wartet auf Handshake: bei Weg A gibt es kein CTS/DSR/DCD -- im Terminalprogramm Flusssteuerung abschalten oder Weg B |

## Quellen

- TI, MAX3232 Datenblatt SLLS410 (Pinbelegung, Figure 9-1
  Kondensatorwerte, Layout-Hinweise):
  https://www.ti.com/lit/gpn/max3232
- Die Zeichnungen erzeugt `tools/rs232_zeichnungen.py`;
  `test/host/run.sh` prueft, dass sie zum Generator passen.

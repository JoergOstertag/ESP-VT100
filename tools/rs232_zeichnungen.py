#!/usr/bin/env python3
"""Erzeugt die Zeichnungen des RS232-Adapters als SVG:

  doc/rs232/schaltplan.svg    Selbstbau mit MAX3232 (DIP-16)
  doc/rs232/verdrahtung.svg   Fertigmodul "MAX3232 RS232 <-> TTL"

Aufruf (aus dem Projektordner):  python3 tools/rs232_zeichnungen.py
Mit --pruefen werden die Dateien nicht geschrieben, sondern mit dem Stand
im Projekt verglichen (Rueckgabe 1 bei Abweichung) -- so prueft
test/host/run.sh, dass die SVGs zum Generator passen.

Quelle der MAX3232-Belegung und Kondensatorwerte: TI-Datenblatt SLLS410
(Pinbelegung DIP/SOIC-16, Figure 9-1: bei VCC 3,3 V alle C = 0,1 uF).
"""
import os
import sys

# ------------------------------------------------------------ SVG-Helfer


class Svg:
    """Sammelt SVG-Elemente; Koordinaten in px, Ursprung oben links."""

    def __init__(self, breite, hoehe):
        self.breite, self.hoehe = breite, hoehe
        self.teile = []

    def linie(self, *punkte, farbe="black", breite=2):
        pfad = " ".join(f"{x},{y}" for x, y in punkte)
        self.teile.append(f'<polyline points="{pfad}" fill="none" stroke="{farbe}" '
                          f'stroke-width="{breite}" stroke-linejoin="round"/>')

    def pfad(self, d, farbe="black", breite=2):
        self.teile.append(f'<path d="{d}" fill="none" stroke="{farbe}" stroke-width="{breite}"/>')

    def kasten(self, x, y, w, h, fuellung="none", rand="black", breite=2, rund=0):
        self.teile.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rund}" '
                          f'fill="{fuellung}" stroke="{rand}" stroke-width="{breite}"/>')

    def punkt(self, x, y, r=4, farbe="black"):
        self.teile.append(f'<circle cx="{x}" cy="{y}" r="{r}" fill="{farbe}"/>')

    def text(self, x, y, t, groesse=13, anker="start", fett=False, farbe="black", schrift=None):
        t = t.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
        extra = ' font-weight="bold"' if fett else ""
        if schrift:
            extra += f' font-family="{schrift}"'
        self.teile.append(f'<text x="{x}" y="{y}" font-size="{groesse}" text-anchor="{anker}" '
                          f'fill="{farbe}"{extra}>{t}</text>')

    def masse(self, x, y):
        """Massesymbol: Leitung 10 px nach unten, dann drei kuerzer werdende Striche."""
        self.linie((x, y), (x, y + 10))
        for i, w in enumerate((16, 10, 4)):
            self.linie((x - w / 2, y + 10 + 4 * i), (x + w / 2, y + 10 + 4 * i))

    def kondensator_senkrecht(self, x, y_oben, y_unten, name, links=True, mitte=None):
        """Kondensator in einer senkrechten Leitung von y_oben nach y_unten;
        mitte = Lage der Platten (Vorgabe: halber Weg)."""
        if mitte is None:
            mitte = (y_oben + y_unten) / 2
        self.linie((x, y_oben), (x, mitte - 4))
        self.linie((x, mitte + 4), (x, y_unten))
        self.linie((x - 12, mitte - 4), (x + 12, mitte - 4), breite=3)
        self.linie((x - 12, mitte + 4), (x + 12, mitte + 4), breite=3)
        if links:
            self.text(x - 16, mitte + 5, name, 12, "end")
        else:
            self.text(x + 16, mitte + 5, name, 12)

    def svg(self):
        kopf = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{self.breite}" height="{self.hoehe}" '
                f'viewBox="0 0 {self.breite} {self.hoehe}" font-family="Helvetica, Arial, sans-serif">\n'
                f'<rect width="{self.breite}" height="{self.hoehe}" fill="white"/>\n')
        return kopf + "\n".join(self.teile) + "\n</svg>\n"


# --------------------------------------------------------- Schaltplan


def schaltplan():
    s = Svg(1000, 670)
    s.text(500, 34, "ESP-VT100: RS232-Adapter mit MAX3232 (Selbstbau)", 20, "middle", fett=True)
    s.text(500, 56, "Versorgung 3,3 V aus P3/P4 des JC3248W535C -- Firmware-Umgebung jc3248w535c_p3",
           13, "middle")

    # U1 MAX3232: Gehaeuse x 400..540, Pins im 40-px-Raster ab y 130
    ix0, ix1, y0 = 400, 540, 130
    s.kasten(ix0, 100, ix1 - ix0, 340)
    s.text((ix0 + ix1) / 2, 92, "U1  MAX3232 (DIP-16)", 14, "middle", fett=True)
    links = [(1, "C1+"), (2, "V+"), (3, "C1-"), (4, "C2+"), (5, "C2-"), (6, "V-"),
             (7, "T2OUT"), (8, "R2IN")]
    rechts = [(16, "VCC"), (15, "GND"), (14, "T1OUT"), (13, "R1IN"), (12, "R1OUT"),
              (11, "T1IN"), (10, "T2IN"), (9, "R2OUT")]
    py = {}
    for r, (nr, name) in enumerate(links):
        y = y0 + 40 * r
        py[nr] = y
        s.linie((ix0 - 30, y), (ix0, y))
        s.text(ix0 + 6, y + 5, name, 12)
        s.text(ix0 - 15, y - 5, str(nr), 11, "middle", farbe="#555")
    for r, (nr, name) in enumerate(rechts):
        y = y0 + 40 * r
        py[nr] = y
        s.linie((ix1, y), (ix1 + 30, y))
        s.text(ix1 - 6, y + 5, name, 12, "end")
        s.text(ix1 + 15, y - 5, str(nr), 11, "middle", farbe="#555")
    s.text((ix0 + ix1) / 2, 452, "TI-Namen: T1IN=DIN1, T1OUT=DOUT1,", 11, "middle", farbe="#555")
    s.text((ix0 + ix1) / 2, 466, "R1IN=RIN1, R1OUT=ROUT1 (2 ebenso)", 11, "middle", farbe="#555")

    sl, sr = ix0 - 30, ix1 + 30  # Enden der Pin-Stummel

    # Ladungspumpe: C1 an 1/3, C2 an 4/5 (senkrecht bei x 330)
    s.linie((sl, py[1]), (330, py[1]))
    # Platten zwischen Pin 1 und 2, damit sie nicht auf der V+-Leitung liegen
    s.kondensator_senkrecht(330, py[1], py[3], "C1 100n", mitte=(py[1] + py[2]) / 2)
    s.linie((330, py[3]), (sl, py[3]))
    s.linie((sl, py[4]), (330, py[4]))
    s.kondensator_senkrecht(330, py[4], py[5], "C2 100n")
    s.linie((330, py[5]), (sl, py[5]))
    # V+ (Pin 2) ueber C3 an Masse; die Leitung springt ueber C1 (kein Knoten)
    s.pfad(f"M{sl} {py[2]} H336 A6 6 0 0 0 324 {py[2]} H200")
    s.kondensator_senkrecht(200, py[2], py[2] + 56, "C3 100n")
    s.masse(200, py[2] + 56)
    # V- (Pin 6) ueber C4 an Masse
    s.linie((sl, py[6]), (200, py[6]))
    s.kondensator_senkrecht(200, py[6], py[6] + 56, "C4 100n")
    s.masse(200, py[6] + 56)
    # T2OUT treibt CTS/DSR/DCD dauerhaft aktiv (T2IN liegt an Masse)
    s.text(sl - 6, py[7] + 5, "CTS/DSR/DCD", 12, "end", fett=True, farbe="#0050b0")
    s.text(sl - 6, py[8] + 5, "n.c.", 12, "end", farbe="#555")

    # rechts: VCC mit Abblock-C5, GND
    s.linie((sr, py[16]), (660, py[16]))
    s.punkt(620, py[16])
    s.text(620, py[16] - 8, "+3V3", 12, "middle", fett=True, farbe="#c00000")
    s.kondensator_senkrecht(660, py[16], py[16] + 44, "C5 100n", links=False)
    s.masse(660, py[16] + 44)
    s.linie((sr, py[15]), (600, py[15]))
    s.masse(600, py[15])
    # zum ESP32 (Netznamen, Gegenstueck unten links an J1)
    s.text(sr + 6, py[12] + 5, "RX_ESP (zu IO17)", 12, fett=True, farbe="#007000")
    s.text(sr + 6, py[11] + 5, "TX_ESP (von IO18)", 12, fett=True, farbe="#007000")
    s.linie((sr, py[10]), (600, py[10]))
    s.masse(600, py[10])
    s.text(sr + 6, py[9] + 5, "n.c.", 12, farbe="#555")

    # X1: D-Sub 9 Buchse, DCE-Belegung (wie ein Modem): Pin n bei y 170+40(n-1)
    dx0, dx1 = 820, 900
    s.kasten(dx0, 140, dx1 - dx0, 380, rund=10)
    s.text((dx0 + dx1) / 2, 116, "X1  D-Sub 9 Buchse", 14, "middle", fett=True)
    s.text((dx0 + dx1) / 2, 132, "DCE-Belegung, Namen wie am PC", 12, "middle")
    db = {}
    namen = {1: "DCD", 2: "RXD", 3: "TXD", 4: "DTR", 5: "GND", 6: "DSR", 7: "RTS", 8: "CTS", 9: "RI"}
    # Richtung aus Sicht des Adapters (Ausgang = Adapter treibt die Leitung)
    richtung = {1: "Ausg.", 2: "Ausg.", 3: "Eing.", 4: "", 5: "", 6: "Ausg.", 7: "", 8: "Ausg.", 9: ""}
    for n in range(1, 10):
        y = 170 + 40 * (n - 1)
        db[n] = y
        s.linie((dx0 - 30, y), (dx0, y))
        s.text(dx0 + 8, y + 5, f"{n} {namen[n]}", 12)
        if richtung[n]:
            s.text(dx1 + 6, y + 5, richtung[n], 11, farbe="#555")
    dl = dx0 - 30
    # Daten: T1OUT -> Pin 2 (zur RXD der Gegenstelle), Pin 3 (deren TXD) -> R1IN
    s.linie((sr, py[14]), (dl, db[2]))
    s.linie((sr, py[13]), (dl, db[3]))
    s.linie((dl, db[5]), (760, db[5]))
    s.masse(760, db[5])
    for n in (1, 6, 8):
        s.text(dl - 6, db[n] + 5, "CTS/DSR/DCD", 12, "end", fett=True, farbe="#0050b0")
    for n in (4, 7, 9):
        s.text(dl - 6, db[n] + 5, "n.c.", 12, "end", farbe="#555")

    # J1: Stecker P3 (oder P4) am Board
    jx, jy = 40, 500
    s.kasten(jx, jy, 120, 140)
    s.text(jx, jy - 24, "J1  P3 (oder P4) am JC3248W535C", 14, fett=True)
    s.text(jx, jy - 8, "Reihenfolge wie im Siebdruck, P3 und P4 gleich belegt", 11, farbe="#555")
    for i, (sig, netz, farbe) in enumerate((("GND", None, None), ("3V3", "+3V3", "#c00000"),
                                             ("IO17", "RX_ESP", "#007000"),
                                             ("IO18", "TX_ESP", "#007000"))):
        y = jy + 25 + 32 * i
        s.text(jx + 10, y + 5, sig, 13)
        s.linie((jx + 120, y), (jx + 160, y))
        if netz is None:
            s.linie((jx + 160, y), (jx + 190, y))
            s.masse(jx + 190, y)
        else:
            s.text(jx + 166, y + 5, netz, 12, fett=True, farbe=farbe)

    # Hinweise
    hx, hy = 400, 556
    hinweise = [
        "Alle Kondensatoren 100 nF Keramik (TI-Datenblatt, VCC = 3,3 V); C3 darf auch an VCC.",
        "VCC NUR aus 3V3 speisen: an +5 V gaebe R1OUT 5 V auf den 3,3-V-Eingang IO17.",
        "Netznamen gleicher Farbe sind verbunden (RX_ESP, TX_ESP, +3V3, CTS/DSR/DCD).",
        "T2IN an Masse: T2OUT liegt dauerhaft positiv = CTS, DSR, DCD aktiv (kein Handshake).",
        "X1 wie ein Modem belegt: PC oder USB-RS232-Adapter (Stecker) mit 1:1-Kabel.",
    ]
    for i, h in enumerate(hinweise):
        s.text(hx, hy + 20 * i, h, 12)
    return s.svg()


# ------------------------------------------------------ Verdrahtung Modul


def verdrahtung():
    s = Svg(1000, 440)
    s.text(500, 34, "ESP-VT100: RS232-Adapter aus einem Fertigmodul", 20, "middle", fett=True)
    s.text(500, 56, "MAX3232-Modul mit D-Sub-9-Buchse, Versorgung 3,3 V aus P3/P4", 13, "middle")

    # Board-Stecker P3
    s.kasten(40, 110, 200, 200, fuellung="#0a1e14", rand="#5a6e64", rund=6)
    s.text(140, 135, "JC3248W535C", 14, "middle", fett=True, farbe="white")
    s.text(140, 152, "Stecker P3 (oder P4)", 12, "middle", farbe="#ddd")
    # Modul zuerst, damit Adern und Pin-Namen darueber liegen
    s.kasten(552, 110, 260, 200, fuellung="#1a3a8a", rand="#0a2050", rund=6)
    s.text(682, 135, "MAX3232-Modul", 14, "middle", fett=True, farbe="white")
    s.text(682, 152, "RS232 <-> TTL, 3,0 bis 5,5 V", 12, "middle", farbe="#ddd")
    for i, t in enumerate(("TXD/RXD-Namen", "uneinheitlich:", "Schleifentest", "(Anleitung)")):
        s.text(712, 226 + 14 * i, t, 11, farbe="#ffd")

    adern = [("GND", "#222222", "GND"), ("3V3", "#d00000", "VCC"),
             ("IO17 (RX)", "#00a000", "TTL-Ausgang"), ("IO18 (TX)", "#e0b000", "TTL-Eingang")]
    for i, (pin, farbe, modul) in enumerate(adern):
        y = 185 + 34 * i
        s.kasten(222, y - 6, 12, 12, fuellung="#d7aa3c", rand="#d7aa3c", breite=1)
        s.text(214, y + 5, pin, 13, "end", farbe="white")
        s.linie((234, y), (560, y), farbe=farbe, breite=5)
        s.kasten(560, y - 6, 12, 12, fuellung="#d7aa3c", rand="#d7aa3c", breite=1)
        s.text(580, y + 5, modul, 13, farbe="white")

    # D-Sub auf dem Modul
    s.pfad("M812 150 L870 165 L870 255 L812 270 Z", farbe="#999", breite=3)
    s.text(842, 290, "D-Sub 9", 12, "middle")
    s.text(842, 304, "Buchse", 12, "middle")

    # Kabel zur Gegenstelle
    s.linie((870, 210), (950, 210), farbe="#666", breite=8)
    s.text(950, 190, "1:1-Kabel", 12, "end")
    s.text(950, 240, "zum PC /", 12, "end")
    s.text(950, 254, "USB-RS232", 12, "end")

    hinweise = [
        "VCC des Moduls an 3V3, NIE an +5 V: sonst liefert der TTL-Ausgang 5 V an IO17 (verkraftet nur 3,3 V).",
        "TTL-Eingang = Pin, den der Treiber T1IN liest (ESP sendet darauf); TTL-Ausgang = R1OUT (ESP empfaengt).",
        "Firmware: pio run -e jc3248w535c_p3 -t upload (Terminal auf IO17/IO18).",
    ]
    for i, h in enumerate(hinweise):
        s.text(40, 360 + 22 * i, h, 13)
    return s.svg()


# --------------------------------------------------------------- Ablauf


def main():
    wurzel = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
    ziel = os.path.join(wurzel, "doc", "rs232")
    dateien = {"schaltplan.svg": schaltplan(), "verdrahtung.svg": verdrahtung()}
    if len(sys.argv) > 1 and sys.argv[1] == "--pruefen":
        fehler = 0
        for name, inhalt in dateien.items():
            pfad = os.path.join(ziel, name)
            if not os.path.exists(pfad) or open(pfad, encoding="utf-8").read() != inhalt:
                print(f"FEHLER: doc/rs232/{name} passt nicht zu tools/rs232_zeichnungen.py")
                fehler += 1
        if fehler == 0:
            print("doc/rs232/*.svg passen zu tools/rs232_zeichnungen.py")
        return 1 if fehler else 0
    os.makedirs(ziel, exist_ok=True)
    for name, inhalt in dateien.items():
        with open(os.path.join(ziel, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(inhalt)
        print(f"doc/rs232/{name} geschrieben")
    return 0


if __name__ == "__main__":
    sys.exit(main())

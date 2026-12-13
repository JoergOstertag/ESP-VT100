#!/usr/bin/env bash
# Host-Tests ohne Board: Terminalmodell, Tastenuebersetzung, Steckerzeichnung.
#
#   test/host/run.sh          # bauen und pruefen
#   test/host/run.sh --svg    # doc/stecker.svg aus src/stecker_bild.h neu schreiben
#
#--man--
# Uebersetzt src/vt100.cpp und src/tasten.cpp mit test/host/vt100_test.cpp
# in ein frisches Temp-Verzeichnis (wird danach geloescht) und startet den
# Test.
# Erzeugt ausserdem die Steckerzeichnung aus src/stecker_bild.h (dieselbe
# Tabelle, die die Firmware zeichnet) und vergleicht sie mit
# doc/stecker.svg; weicht sie ab, ist die Datei mit --svg neu zu schreiben.
# Nur --svg schreibt ins Projekt, der normale Lauf nicht.
# Braucht g++ (Ubuntu: build-essential, Windows: Cygwin-Shell mit g++).
# Rueckgabe: 0 = alles bestanden, 1 = Fehler, 2 = falscher Aufruf.
set -eu

kopf() { sed -n '2,/^set -eu/p' "$0" | sed '$d'; }
case "${1:-}" in
    -h|--help) kopf | sed '/^#--man--/,$d' | sed 's/^# \{0,1\}//'
               echo "Ausfuehrliche Beschreibung: $0 --man"; exit 0 ;;
    --man)     kopf | grep -v '^#--man--' | sed 's/^# \{0,1\}//'; exit 0 ;;
    ""|--svg)  ;;
    *)         echo "Unbekannte Option: $1" >&2; kopf | sed '/^#--man--/,$d' | sed 's/^# \{0,1\}//' >&2; exit 2 ;;
esac

case "$(uname -s)" in
    CYGWIN*|MINGW*|MSYS*) PLATFORM=cygwin ;;
    Linux)                PLATFORM=linux  ;;
    *)                    PLATFORM=other  ;;
esac
[ "$PLATFORM" = other ] && echo "Plattform $(uname -s) ungetestet" >&2

command -v g++ >/dev/null 2>&1 || { echo "g++ fehlt" >&2; exit 1; }

hier=$(cd "$(dirname "$0")" && pwd)
wurzel="$hier/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

g++ -std=c++17 -Wall -Wextra -DBOARD_ESP32S3_JC3248W535C -o "$tmp/stecker_svg" "$hier/stecker_svg.cpp"
"$tmp/stecker_svg" > "$tmp/stecker.svg"
if [ "${1:-}" = --svg ]; then
    mkdir -p "$wurzel/doc"
    cp "$tmp/stecker.svg" "$wurzel/doc/stecker.svg"
    echo "doc/stecker.svg neu geschrieben"
    exit 0
fi

g++ -std=c++17 -Wall -Wextra -O1 -o "$tmp/vt100_test" \
    "$hier/vt100_test.cpp" "$wurzel/src/vt100.cpp" "$wurzel/src/tasten.cpp"
"$tmp/vt100_test"

if cmp -s "$tmp/stecker.svg" "$wurzel/doc/stecker.svg"; then
    echo "doc/stecker.svg passt zu src/stecker_bild.h"
else
    echo "FEHLER: doc/stecker.svg passt nicht zu src/stecker_bild.h -- $0 --svg" >&2
    exit 1
fi

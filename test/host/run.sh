#!/usr/bin/env bash
# Host-Test des Terminalmodells (src/vt100.cpp) ohne Board.
#
#   test/host/run.sh        # bauen und ausfuehren
#
#--man--
# Uebersetzt src/vt100.cpp mit test/host/vt100_test.cpp in ein frisches
# Temp-Verzeichnis (wird danach geloescht) und startet den Test.
# Braucht g++ (Ubuntu: build-essential, Windows: Cygwin oder Git Bash mit g++).
# Rueckgabe: 0 = alle Pruefungen bestanden, sonst 1.
set -eu

case "${1:-}" in
    -h|--help) sed -n '2,/^#--man--/p' "$0" | sed '$d' | sed 's/^# \{0,1\}//'
               echo "Ausfuehrliche Beschreibung: $0 --man"; exit 0 ;;
    --man)     sed -n '2,/^set -eu/p' "$0" | sed '$d' | grep -v '^#--man--' | sed 's/^# \{0,1\}//'; exit 0 ;;
    "")        ;;
    *)         echo "Unbekannte Option: $1" >&2; exit 2 ;;
esac

case "$(uname -s)" in
    CYGWIN*|MINGW*|MSYS*) PLATFORM=cygwin ;;
    Linux)                PLATFORM=linux  ;;
    *)                    PLATFORM=other  ;;
esac
[ "$PLATFORM" = other ] && echo "Plattform $(uname -s) ungetestet" >&2

command -v g++ >/dev/null 2>&1 || { echo "g++ fehlt" >&2; exit 1; }

hier=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

g++ -std=c++17 -Wall -Wextra -O1 -o "$tmp/vt100_test" \
    "$hier/vt100_test.cpp" "$hier/../../src/vt100.cpp"
"$tmp/vt100_test"

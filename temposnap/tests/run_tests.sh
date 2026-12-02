#!/bin/sh
# Checks of tempo snap's detector on a computer (snap_core.h, the same text the pack compiles):
#   --selftest  the arithmetic: the float of a ratio against the compiler's, tenths, the division, the log, the prior
#   --synth     eight made drums (four tempos, a take and a loop each): the tempo, how sure, bar 1
#   sh temposnap/tests/run_tests.sh
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=$(mktemp -d)
c++ -std=c++17 -O2 -Wall -Wextra -o "$WORK/snap_host" "$HERE/snap_host.cpp"
"$WORK/snap_host" --selftest
"$WORK/snap_host" --synth
rm -rf "$WORK"

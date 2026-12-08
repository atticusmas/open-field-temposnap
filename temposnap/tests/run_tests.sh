#!/bin/sh
# Checks of tempo snap on a computer (snap_core.h and move_core.h, the same text the pack compiles):
#   move_test   version 2's move onto TE's grid: the bar in frames x 16384 exact, the two offsets, the choice of way,
#               the copy of whole tracks against a plain reference
#   --selftest  the arithmetic: the float of a ratio against the compiler's, tenths, the division, the log, the prior
#   --synth     eight made drums (four tempos, a take and a loop each): the tempo, how sure, bar 1
#   sh temposnap/tests/run_tests.sh
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=$(mktemp -d)
c++ -std=c++17 -O2 -Wall -Wextra -o "$WORK/move_test" "$HERE/move_test.cpp"
"$WORK/move_test"
c++ -std=c++17 -O2 -Wall -Wextra -o "$WORK/snap_host" "$HERE/snap_host.cpp"
"$WORK/snap_host" --selftest
"$WORK/snap_host" --synth
rm -rf "$WORK"

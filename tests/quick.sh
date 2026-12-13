#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Fast self-verification loop for day-to-day work.
# Full suite (tests/run_tests.sh) remains the gate; this is the inner loop.
#
# Usage: tests/quick.sh [test ...]      (default: smoke)
#   smoke       package boundaries + storage + presets + input + MIDI parser (~30 s after build)
#   <name>      compile + run tests/<name>_test.c with the runner's flags (e.g. chord, ui, regress)
#               NOTE: tests needing fixtures/args (slice, adpcm demos, fuzz counts) are NOT
#               supported here -- use tests/run_tests.sh for those.
set -e
export AC79_SDK="${AC79_SDK:-$HOME/fw-AC79_AIoT_SDK}"
cd "$(dirname "$0")/.."
OUT=build/host
mkdir -p "$OUT"
# same hardware-layer includes as tests/run_tests.sh (firmware/hal, then felucca-bsp)
HALI="-Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 -Ifirmware/src"
CC="${CC:-cc} -O1 -Wall -Wno-unused-function $HALI"
fail=0
run() { echo "== $1"; shift; "$@" || fail=1; }

./build.sh

if [ $# -eq 0 ]; then set -- smoke; fi
for t in "$@"; do
    case "$t" in
    smoke)
        run "package flash boundaries (synthetic SDK)" python3 tests/fm1pkg_test.py
        $CC -o "$OUT/storage_test" tests/storage_test.c
        run "flash storage (A/B, torn writes)" "$OUT/storage_test"
        $CC -o "$OUT/upreset_test" tests/upreset_test.c
        run "user presets" "$OUT/upreset_test"
        $CC -o "$OUT/input_test" tests/input_test.c
        run "keys/buttons/encoders" "$OUT/input_test"
        $CC -o "$OUT/midi_uart_test" tests/midi_uart_test.c
        run "TRS MIDI parser" "$OUT/midi_uart_test"
        $CC -Ibuild/gen -o "$OUT/willware_test" tests/willware_test.c -lm
        run "Willware pack: 3 auto tracks + live scale-locked lead" "$OUT/willware_test"
        $CC -Ibuild/gen -o "$OUT/loudness_test" tests/loudness_test.c -lm
        run "Willware loudness: auto and lead mixes stay within a 2.5 dB band" "$OUT/loudness_test"
        ;;
    *)
        $CC -Ibuild/gen -Ifirmware/src -o "$OUT/$t" "tests/$t.c" -lm
        run "$t" "$OUT/$t"
        ;;
    esac
done
echo "quick.sh: fail=$fail"
exit "$fail"

#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Capture Willware LCD frames from fm1-live.
#   capture.sh OUTDIR [MILLISECONDS] [INPUT_SCRIPT]
# INPUT_SCRIPT is fm1-live's script: "ms:event,..." (see --help / the skill reference).
# Default: PLAY, turn K1..K4, hold a key. Override with VIS_KEYS or the third argument.
# Env: FM1_LIVE, FWSC.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
out=${1:-$root/build/vis/capture}
ms=${2:-7200}
keys=${3:-${VIS_KEYS:-"1800:PLAY,2600:e2:4,3400:e3:4,4200:e4:4,5000:e5:4,5800:C4@100,6400:C4^"}}
fwsc=${FWSC:-$root/build/felucca.fwsc}
live=${FM1_LIVE:-$("$here/get-emu.sh")}

if [ ! -f "$fwsc" ]; then
    echo "capture.sh: no $fwsc; run ./build.sh first" >&2
    exit 1
fi

mkdir -p "$out/work"
rm -rf "$out/frames"
( cd "$out" && FM1_BENCH_KEYS="$keys" "$live" --fwsc "$fwsc" --shot "$ms" --record frames --lcd-only ) \
    >"$out/capture.log" 2>&1 || {
        echo "capture.sh: fm1-live failed; see $out/capture.log" >&2
        exit 1
    }
frames=$(find "$out/frames" -name '*.ppm' | wc -l | tr -d ' ')
echo "$out: $frames frames ($ms ms), input: $keys"

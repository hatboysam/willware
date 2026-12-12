#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Render a Willware pack on the host with the real Felucca DSP.
#   render.sh OUT.wav [PACK] [SECONDS]
# env: LEAD=1 (scratch melody on track 4), SOLO=1..4 (mute the others)
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
out=${1:-ww.wav}
pack=${2:-2}
secs=${3:-20}
bin="$root/build/host/ww_render"
mkdir -p "$root/build/host"
# Always compile: the renderer includes the firmware sources, so a cached binary
# would silently render the previous pack code.
cc -O2 -w -I"$root/build/gen" -I"$root/firmware/src" -I"$root/firmware/bsp/chip" \
   -I"$root" -o "$bin" "$here/ww_render.c" -lm
exec "$bin" "$out" "$pack" "$secs"

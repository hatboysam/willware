#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Build the latest Willware package and flash a connected FM-1 over USB-MIDI.
#
#   tools/flash.sh                 build, check the device, flash
#   tools/flash.sh --no-build      flash build/felucca.fwsc as it is
#   tools/flash.sh --info          print the connected FM-1's identity, flash nothing
#   tools/flash.sh --dry-run       build and check, print the flash command, stop
#
# Options: --port NAME (MIDI port substring), --package FILE, --force,
#          --no-build, --info, --dry-run, --help.
# The first run creates build/.flash-venv and installs mido + python-rtmidi.
set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
pkg="$root/build/felucca.fwsc"
do_build=1
do_info=0
do_dry=0
do_force=0
port=""

usage()
{
    sed -n '3,12p' "$0" | sed 's/^# \{0,1\}//'
}

while [ $# -gt 0 ]; do
    case "$1" in
    --no-build)  do_build=0 ;;
    --info)      do_info=1 ;;
    --dry-run)   do_dry=1 ;;
    --force)     do_force=1 ;;
    --port)      [ $# -ge 2 ] || { echo "flash: --port needs a name" >&2; exit 2; }
                 port=$2; shift ;;
    --package)   [ $# -ge 2 ] || { echo "flash: --package needs a path" >&2; exit 2; }
                 pkg=$2; shift ;;
    -h|--help)   usage; exit 0 ;;
    *)           echo "flash: unknown option: $1" >&2; usage >&2; exit 2 ;;
    esac
    shift
done

if [ "$do_info" = 1 ]; then
    do_build=0
fi

# A private environment keeps Homebrew / system Python clean. It is under
# build/ (ignored by git) and is recreated if it is missing or broken.
venv="$root/build/.flash-venv"
py="$venv/bin/python"
if [ ! -x "$py" ]; then
    echo "flash: creating the Python MIDI environment"
    python3 -m venv "$venv" || {
        echo "flash: python3 -m venv failed; install Python 3 with venv support" >&2
        exit 1
    }
fi
if ! "$py" -c 'import mido, rtmidi' >/dev/null 2>&1; then
    echo "flash: installing mido + python-rtmidi (first run only)"
    "$py" -m pip install --quiet --disable-pip-version-check mido python-rtmidi || {
        echo "flash: could not install mido / python-rtmidi (needs network + a compiler)" >&2
        exit 1
    }
fi

if [ "$do_build" = 1 ]; then
    echo "flash: building the latest firmware"
    ( cd "$root" && ./build.sh )
fi

if [ ! -f "$pkg" ]; then
    echo "flash: no package at $pkg" >&2
    echo "flash: run without --no-build, or pass --package FILE" >&2
    exit 2
fi

if pgrep -f 'fm1-live' >/dev/null 2>&1; then
    echo "flash: note: fm1-live is running; close it if it holds the Felucca MIDI port" >&2
fi

set -- --info
if [ -n "$port" ]; then
    set -- "$@" --port "$port"
fi
if ! "$py" "$root/tools/fm1_install.py" "$@"; then
    echo "flash: no FM-1 found. Check USB, close anything using the Felucca MIDI port," >&2
    echo "flash: or pass --port NAME." >&2
    exit 3
fi
if [ "$do_info" = 1 ]; then
    exit 0
fi

set -- --yes
if [ -n "$port" ]; then
    set -- "$@" --port "$port"
fi
if [ "$do_force" = 1 ]; then
    set -- "$@" --force
fi

if [ "$do_dry" = 1 ]; then
    echo "flash: would run: $py tools/fm1_install.py $* $pkg"
    exit 0
fi

echo "flash: writing $pkg"
if "$py" "$root/tools/fm1_install.py" "$@" "$pkg"; then
    echo "flash: done"
else
    rc=$?
    echo "flash: install failed (exit $rc); the device may still be in update mode" >&2
    echo "flash: run tools/flash.sh again to finish the write" >&2
    exit "$rc"
fi

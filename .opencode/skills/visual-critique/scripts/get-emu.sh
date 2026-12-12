#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Fetch fm1-live 0.6.0 once into build/fm1-emu/ and print the binary path.
# Override with FM1_LIVE=/path/to/fm1-live.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
if [ -n "$FM1_LIVE" ] && [ -x "$FM1_LIVE" ]; then
    echo "$FM1_LIVE"
    exit 0
fi
ver=0.6.0
os=$(uname -s)
arch=$(uname -m)
case "$os" in
    Darwin) name="macos-universal" ;;
    Linux)  case "$arch" in arm64|aarch64) name="linux-arm64" ;; *) name="linux-x86_64" ;; esac ;;
    *) echo "get-emu.sh: unsupported OS $os" >&2; exit 1 ;;
esac
dir="$root/build/fm1-emu"
bin="$dir/fm1-emu-$ver-$name/fm1-live"
if [ ! -x "$bin" ]; then
    mkdir -p "$dir"
    echo "get-emu.sh: downloading fm1-emu $ver ($name)…" >&2
    curl -L --fail -o "$dir/fm1-emu.tar.gz" \
        "https://github.com/joakimeriksson/fm1-emu/releases/download/v$ver/fm1-emu-$ver-$name.tar.gz" >&2
    tar xzf "$dir/fm1-emu.tar.gz" -C "$dir"
    if [ "$os" = Darwin ]; then
        xattr -d com.apple.quarantine "$bin" "$(dirname "$bin")/fm1-emu" 2>/dev/null || true
    fi
fi
echo "$bin"

#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Build a labeled contact sheet from fm1-live's 240x240 PPM frames.

  sheet.py FRAMES OUT.png [--events "1800:PLAY,2600:K1,..."]
                        [--offsets -80,-16,32,96,192,320]
                        [--cols 4] [--count 16] [--gif] [--gif-step 2] [--scale 1]

frames are captured at 16 ms each. With --events, each event gets one row of
frames at t+offset; without it, --count frames are sampled evenly.
--gif also writes OUT.gif (default every --gif-step frames).
"""
from __future__ import annotations

import argparse
import glob
import os
import sys

try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:
    sys.exit("sheet.py: Pillow is required (python3 -m pip install Pillow)")

FRAME_MS = 16


def load_frames(pattern: str) -> list[str]:
    files = sorted(glob.glob(os.path.join(pattern, "*.ppm")))
    if not files:
        files = sorted(glob.glob(pattern))
    if not files:
        sys.exit(f"sheet.py: no frames in {pattern}")
    return files


def font(size: int):
    try:
        return ImageFont.load_default(size=size)
    except TypeError:
        return ImageFont.load_default()


def idx_for_ms(ms: int, n: int) -> int:
    return max(0, min(n - 1, int(round(ms / FRAME_MS))))


def parse_events(s: str) -> list[tuple[int, str]]:
    out = []
    for part in s.split(","):
        part = part.strip()
        if not part:
            continue
        t, _, label = part.partition(":")
        out.append((int(float(t)), label.strip() or f"{t}ms"))
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("frames")
    ap.add_argument("out")
    ap.add_argument("--events", default="")
    ap.add_argument("--offsets", default="-80,-16,32,96,192,320")
    ap.add_argument("--cols", type=int, default=4)
    ap.add_argument("--count", type=int, default=16)
    ap.add_argument("--gif", action="store_true")
    ap.add_argument("--gif-step", type=int, default=2)
    ap.add_argument("--scale", type=int, default=1)
    args = ap.parse_args()

    files = load_frames(args.frames)
    n = len(files)
    offsets = [int(x) for x in args.offsets.split(",") if x.strip()]
    events = parse_events(args.events) if args.events else []

    picks: list[tuple[int, str]] = []
    if events:
        for t, label in events:
            for off in offsets:
                picks.append((idx_for_ms(t + off, n), f"{label} {t + off}ms"))
    else:
        for k in range(args.count):
            i = int(round(k * (n - 1) / max(1, args.count - 1)))
            picks.append((i, f"{i} {i * FRAME_MS}ms"))

    cols = max(1, args.cols)
    rows = (len(picks) + cols - 1) // cols
    scale = max(1, args.scale)
    probe = Image.open(files[0])
    w, h = probe.size[0] * scale, probe.size[1] * scale
    label_h = 20
    sheet = Image.new("RGB", (cols * w, rows * (h + label_h) + 8), (18, 18, 22))
    draw = ImageDraw.Draw(sheet)
    f = font(14)

    for k, (i, label) in enumerate(picks):
        im = Image.open(files[i]).convert("RGB")
        if scale != 1:
            im = im.resize((w, h), Image.NEAREST)
        x = (k % cols) * w
        y = (k // cols) * (h + label_h) + 4
        sheet.paste(im, (x, y))
        draw.text((x + 5, y + h + 3), label, fill=(235, 235, 245), font=f)

    sheet.save(args.out)
    print(f"{args.out}: {len(picks)} frames, {sheet.size[0]}x{sheet.size[1]}")

    if args.gif:
        step = max(1, args.gif_step)
        gif_frames = []
        for path in files[::step]:
            im = Image.open(path).convert("RGB")
            if args.scale != 1:
                im = im.resize((w, h), Image.NEAREST)
            gif_frames.append(im)
        gif = os.path.splitext(args.out)[0] + ".gif"
        gif_frames[0].save(gif, save_all=True, append_images=gif_frames[1:],
                           duration=FRAME_MS * step, loop=0, optimize=True)
        print(f"{gif}: {len(gif_frames)} frames")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

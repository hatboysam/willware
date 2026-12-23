---
name: Visual Critique
description: Capture Willware's 240x240 animations from fm1-live, build labeled contact sheets, and use the visual-critic subagent to improve character appeal and input feedback with fast A/B iterations.
---

# Visual Critique

Use this to improve Willware's kid UI, character animation, and input reactions by eye.
The loop is: **build the firmware → script fm1-live inputs → capture LCD frames → labeled
contact sheet → visual-critic critique → smallest drawing change → recapture → same-session
A/B**. The critic gets images, not a long brief, and a hard word budget.

## When to use

- A knob, key or button reaction feels flat, slow, unclear, or unrewarding.
- The buddy or a scene (UFO, guitar, piano, dozer) needs more appeal or personality.
- You changed `ww_draw_char`, `ww_draw_react`, `ww_draw_knobs`, or a scene in
  `firmware/src/willware.c` and need a motion/readability judgement.
- You want to compare two animation variants at 240x240.

## Prerequisites

- `build/felucca.fwsc` exists (`./build.sh`).
- The `visual-critic` subagent is available (Muse Spark 1.3 Contributor).
- `fm1-live` lives at `build/fm1-emu/...`; `scripts/get-emu.sh` downloads it once if missing.
- Python 3 with Pillow (the repo already uses it for UI renders).

## The loop

1. Build the firmware after a drawing change:

   ```sh
   ./build.sh
   ```

2. Capture a scripted animation. The first argument is the output directory, the second
   the length in ms, the third an fm1-live input script (defaults to PLAY + all four knobs
   + a held key):

   ```sh
   .opencode/skills/visual-critique/scripts/capture.sh build/vis/k1 7200 \
     "1800:PLAY,2600:e2:4,3400:e3:4,4200:e4:4,5000:e5:4,5800:C4@100,6400:C4^"
   ```

3. Make a labeled contact sheet around the interesting moments:

   ```sh
   .opencode/skills/visual-critique/scripts/sheet.py build/vis/k1/frames build/vis/k1/events.png \
     --events "1800:PLAY,2600:K1,3400:K2,4200:K3,5000:K4,5800:KEY" --gif
   ```

   The sheet is the critic's primary input. `--gif` also writes an animated GIF for human
   review; if the critic can read it, send both.

4. Ask the critic once, with the event labels and a hard budget:

   ```
   Look at /tmp/vis/k1/events.png. It is a 240x240 Willware kid-UI capture;
   columns are time offsets around PLAY, K1..K4 turns and a held key, labels under each frame.
   Reply <=180 words:
   - SCORE /10 for input feedback + motion appeal.
   - TOP 3 issues, each tied to a frame label.
   - 3 concrete code fixes in ww_draw_* (geometry/timing/colour).
   No praise padding.
   ```

5. Implement the smallest drawing change. Keep the existing dirty-region redraw rules:
   static chrome only when its signature changes, the buddy/scene ~30 fps, and knob-strip
   animation in its own region. Do not redraw all 240x240 every frame.

6. Rebuild, recapture, and send the **same subagent session** the new sheet:

   ```
   Same session, revised. Look at /tmp/vis/k2/events.png vs the previous sheet.
   Reply <=120 words: score /10, what landed, and the one glaring issue left.
   ```

7. Stop at 2–3 rounds, or when the remaining issue is outside the 240x240 / CPU budget.

## Scenario matrix

Capture these separately; do not put everything in one sheet.

- **Idle → PLAY:** transport icon change, first beat bob, four beat dots.
- **Key press:** held key, eyes/mouth, sparkles, release and settle.
- **K1–K4:** one knob per capture, so its reaction and colour are unambiguous.
- **Pack / lead change:** e2 and e1 turns; does the scene swap cleanly?
- **Each scene:** TECHNO/UFO, HOUSE or SINE KEY/piano, BOSSA/guitar, ROCK/dozer.
- **REC / OCT / arrows:** button-press feedback if you add it.

## Token-efficiency rules

- One critique per iteration; ask for **score /10**, **top 3 ordered**, **frame labels**.
- Prefer a 4–6 column labeled sheet over many separate PNGs.
- Use the same `sessionID` for every A/B in a run.
- Ask for code-level fixes by function name (`ww_draw_react`, `ww_draw_char`, …).
- If the critic can read the GIF, send both sheet and GIF; otherwise the sheet is enough.
- Do not ask for a full art direction essay; ask what a 3-year-old sees in the first 100 ms.

## Code map and constraints

See `references/willware-visual-code.md` for the drawing functions, animation state,
colour tokens, dirty-signature rules, input-script mapping, and the current opportunity list.
See `docs/h1-graphics-style.md` for the h1 graphics/style reference, the COZY cat-by-window
style breakdown, and the Willware visual priorities to apply before changing scenes or layout.

## Files

- `scripts/get-emu.sh` — fetch fm1-live 0.6.0 once into `build/fm1-emu/`.
- `scripts/capture.sh` — run a scripted capture to LCD PPM frames.
- `scripts/sheet.py` — labeled contact sheet, optional GIF.
- `references/willware-visual-code.md` — code map, timings, input syntax, traps.

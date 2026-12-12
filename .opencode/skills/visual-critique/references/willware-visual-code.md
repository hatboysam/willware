# Willware visual / motion code map

The kid UI is drawn by `firmware/src/willware.c` into a 240x240 RGB565 LCD. This is the
map the visual critic and the implementer need.

## Screen and helpers

- `cv_begin(w, h, bg)` starts a canvas region; `cv_blit(x, y)` composites it.
- `cv_rect`, `cv_rrect`, `cv_frame`, `cv_line_t`, `cv_text`, `ww_disc`, `ww_ring` draw.
- `lcd_fill` writes straight to the LCD (used by full-screen reactions); `lcd_sync` flushes.
- Colours are RGB565: `T_BG`, `T_THEME`, `T_ACCENT`, `T_INK`, `T_DIM`, and vivid `WW_*`
  constants (`WW_CYAN`, `WW_ORANGE`, `WW_GOLD`, `WW_PURPLE`, `WW_GREEN`, …).

## Drawing functions

| Function | Region / role |
| --- | --- |
| `ww_draw_static` | Full screen chrome: title, transport icon, PACK/LEAD chips, knob strip. |
| `ww_draw_knobs` | 240x46 strip at (0,190): four macro knobs, gauges, icon, pointer wobble. |
| `ww_draw_char` | 160x100 buddy at (40,34): body shape, face, arms, beat dots, key sparkles. |
| `ww_draw_ufo` | TECHNO / SAW LEAD scene. |
| `ww_draw_piano` | SINE KEY / HOUSE keys scene. |
| `ww_draw_guitar` | BOSSA / PLUCK guitar scene. |
| `ww_draw_dozer` | ROCK bulldozer scene. |
| `ww_draw_react` | Full-screen sparse overlay for a knob turn (SUN / WOBBLE / ECHO / ROCKET). |
| `ww_ui_draw` | Owns all dirty signatures, beat timing, blink, scene choice and reaction lifetime. |

## Animation state

- `ww_anim_on`, `ww_anim_kind`, `ww_anim_t0`, `ww_anim_val`: the current knob reaction.
  `WW_REACT_MS` is 650 ms; `WW_ANIM_MS` is 800 ms.
- `ww_anim_for(param)` chooses the reaction: REV → ROCKET, DLY/CHOR → ECHO,
  E5/E6/E1/E3 → WOBBLE, everything else → SUN.
- `ww_ui_macro(k, s)` clamps the macro, starts a knob-strip wobble (`ww_wob_k`, 220 ms),
  and restarts the reaction after a 300 ms gap.
- `ww_wob_k`, `ww_wob_t0`, `ww_wob_last`: the knob just turned; its pointer tilts and its
  disc grows.
- `ww_csig`, `ww_ksig`, `ww_sig`: render signatures. Static chrome redraws only when the
  pack/lead/transport/chord/arp changes; the buddy/scene redraws at roughly 30 fps
  (`fm1_ms / 33`); the knob strip redraws at roughly 18 fps while turning (`fm1_ms / 55`).
- Beat animation derives from `song.g[G_BPM]`: bob, sway, arms, mouth and the four beat
  dots. A key down widens the eyes, opens the grin and hops the body.

## Input script for fm1-live

Syntax: `ms:event,...` — absolute emulated milliseconds.

| Event | Meaning |
| --- | --- |
| `1200:PLAY` | press PLAY |
| `5800:C4@100` | press C4 at velocity 100 |
| `6400:C4^` | release C4 |
| `2600:e2:4` | K1 macro |
| `3400:e3:4` | K2 macro |
| `4200:e4:4` | K3 macro |
| `5000:e5:4` | K4 macro |
| `1500:e0:8` | encoder 0 (SELECT, tempo in the normal UI) |
| `3400:e1:4` | encoder 1 (ALGO: lead step in kid mode) |
| `6200:e6:4` | PRESETS role in `panel.c`; inert in fm1-live 0.6.0 here, so change PACK in the window instead |
| `1000:m903c64` | MIDI note-on C4 into the DIN jack |

Input before roughly 400 ms can be swallowed by the splash; start at 1200 ms or later.
`capture.sh` turns these into `FM1_BENCH_KEYS` and captures PPM frames.

## Capture

```sh
.opencode/skills/visual-critique/scripts/capture.sh build/vis/k1 7200 \
  "1800:PLAY,2600:e2:4,3400:e3:4,4200:e4:4,5000:e5:4,5800:C4@100,6400:C4^"
.opencode/skills/visual-critique/scripts/sheet.py build/vis/k1/frames build/vis/k1/events.png \
  --events "1800:PLAY,2600:K1,3400:K2,4200:K3,5000:K4,5800:KEY" --gif
```

`--shot MS --record DIR --lcd-only` writes one 240x240 PPM every 16 ms plus `audio.raw`.
Frame index × 16 ms is the timestamp. The sheet script labels frames with the event and
`t + offset`; the default offsets show before, at, and after a reaction.

## Budget and redraw rules

- 240x240 is tiny: a 4 px sparkle is visible, a 1 px detail is not far away.
- Keep the buddy/scene in its own canvas; do not clear the whole screen per frame.
- Any value that animates must be part of its region's signature (`ww_csig`, `ww_ksig`, …)
  or it will not redraw.
- After a full-screen reaction, reset `ww_sig`/`ww_csig` so the chrome and buddy return.
- The main loop is real-time audio; avoid large per-pixel loops in draw code.
- A full-screen redraw per frame is the usual cause of flicker/smear. Prefer dirty regions.

## Current opportunities

These are the obvious levers when the critic asks for "more fun":

- **Knob reactions:** currently a sparse overlay (sparkles/rings/rocket/wave) on top of a
  static scene. Add anticipation (1–2 frames before the burst), an impact frame, a settle,
  and make the character emote in the reaction (eyes, mouth, hop, lean).
- **Reaction identity:** colour and shape currently come from `ww_anim_for`; tie the
  reaction to the knob's own colour and icon so K1..K4 feel different.
- **Key feedback:** four fixed sparkles and a grin. Add a small burst per new key, a
  pitch/height cue, or a short trail; release should settle, not snap.
- **Button feedback:** PLAY/REC only change the transport icon. Add a press dip/rebound,
  a flash, or a one-shot ripple on the icon.
- **Character motion:** the beat bob is two steps (−6, −3). Ease it, overshoot, add a
  follow-through on the antenna/ears/horns and a head nod that follows the sway.
- **Scene reactions:** the guitar/piano/dozer/UFO accept `keys` and `playing`; make each
  respond in its own vocabulary (strum, key press, blade lurch, thruster flare).
- **Knob strip:** the wobble runs at ~18 fps; a smooth 30 fps ease with a short settle
  makes a turn feel more physical without moving the whole screen.
- **Pack/lead swap:** e1/e2 changes replace the scene. Add a 1–2 frame wipe or crossfade
  feel (without a full-screen per-frame redraw) so the swap reads as an event.

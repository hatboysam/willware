# AGENTS.md — Willware

Willware is a kid-facing firmware for the M-VAVE FM-1, forked from Felucca 1.8.4.
Every note is in key, three backing tracks play themselves, and keys/knobs should
reward a child with no musical training. `README.md` is the product vision;
`BUILDING.md` and `FELUCCA-README.md` are the upstream/hardware documentation.

## Fast start

| Task | Command |
| --- | --- |
| Build firmware | `./build.sh` |
| Build + smoke + Willware test | `tests/quick.sh` |
| Full regression gate | `tests/run_tests.sh` |
| Print the emulator path | `.opencode/skills/visual-critique/scripts/get-emu.sh` |
| Run the emulator | `fm1-live --fwsc build/felucca.fwsc` |
| Check the connected FM-1 | `tools/flash.sh --info` |
| Flash the connected FM-1 | `tools/flash.sh` |

The build needs Docker, the JieLi toolchain (`tools/get_toolchain.sh`,
`~/.jieli/toolchain`), the AC79 SDK (`~/fw-AC79_AIoT_SDK`), and Python with
Pillow + fontTools. Outputs are `build/felucca.fwsc` (the package to run),
`build/felucca.bin`, and `build/loader/ota.bin`.

For a single fast host test without rebuilding the firmware package:

```sh
cc -O1 -w -Ibuild/gen -Ifirmware/src -Ifirmware/bsp/chip \
   -o /tmp/willware_test tests/willware_test.c -lm && /tmp/willware_test
```

## Where things live

| Path | Role |
| --- | --- |
| `firmware/src/willware.c` | Almost all Willware code: pack arrangements, lead voicing, kid UI, scenes, knob reactions. |
| `firmware/src/ui_input.c` | Routes kid-mode input; owns the 1.2 s SCL/ARP holds and the encoder roles. |
| `firmware/src/ui_draw.c` | Calls `ww_ui_draw()` before drawing the normal page. |
| `firmware/src/main.c` | Calls `ww_boot()` at startup and `ww_evolve_poll()` each frame. |
| `tests/willware_test.c` | Pack structure, scale lock, polyphony, chord/ARP and evolution-section invariants. |
| `tests/loudness_test.c` | Auto/lead loudness guard across all packs and all 16 evolution sections. |
| `docs/h1-graphics-style.md` | h1 graphics/style reference, COZY style breakdown, and Willware visual priorities. |
| `tools/flash.sh` | One-command build + USB-MIDI flash, with its own Python venv. |
| `opencode.json` | `native-audio` and `visual-critic` subagent definitions. |
| `.opencode/skills/native-audio-critique/` | Host audio renderer, parameter map, listening workflow. |
| `.opencode/skills/visual-critique/` | fm1-live capture scripts, contact sheets, visual code map. |
| `.opencode/skills/flash-fm1/` | Flash workflow, options, and recovery notes. |

## Willware architecture

- Four tracks: `0` drums, `1` bass, `2` chords, `3` live lead. Tracks 0–2 are
  sequenced; track 3 has no steps and is played by the keys.
- `ww_apply_pack(p)` resets all four tracks, installs the pack's sounds/macros and
  builds section 0. `ww_boot()` calls it at startup, deliberately overriding the
  autosave. Change a pack by editing its arrangement functions, not by editing
  stored steps.
- Each pack's three auto tracks play a 64-step phrase. `ww_arrange(pack, sect)`
  writes one of 16 sections (8 moods × 2 passes); `ww_evolve_poll()` (called from
  `main.c` every frame) watches track 0's loop and swaps to the next section at
  the loop boundary, resetting to section 0 on stop/pack change. Section 0 is the
  base groove. Keep pattern edits in the `ww_arr_*` functions and level trims in
  `TRIM[][]`; writes are interrupt-locked.
- REC is inert in kid mode: `ui_input.c` masks it from `pressed`, clears
  `ui.rec_t0`, and skips `rec_tap()`, so it cannot arm recording, start transport
  or open the REC layer. Page buttons (except grown-up SCL/ARP holds) are ignored.
- `ww_packs[]` is the source of truth for names, BPM, lead preset list, default
  lead, and lead engine.
- The lead is live-only, A-minor-pentatonic (`P_ROOT=9`, `P_SCALE=6` MPEN) and
  `QN_SNAP`, so every one of the 27 keys lands in scale.
- `ww_lead_voice()` applies the pack's character on top of the selected preset
  (level, sends, filter, drive, insert). `ww_lead_extras()` applies chord/ARP
  modes. Do not replace the preset's oscillator/filter wholesale; packs must keep
  distinct lead voices.
- Chord mode is enabled by holding SCL for 1.2 s; ARP by holding ARP for 1.2 s.
  With chord mode off every lead must be `V_POLY`. ARP rate is deliberately
  `P_ARATE = P_SDIV`, one arp note per sequencer step.
- K1–K4 are per-lead macros from `ww_macros[preset][knob]`; each macro has a
  `lo`/`hi` range. The right top encoder (ALGORITHM) cycles leads within the
  pack; the left top encoder (PRESETS) cycles packs.
- `ww_ui_draw()` owns dirty signatures: static chrome only on pack/lead/transport
  change, scenes at ~30 fps, knob strip at ~30 fps while turning. Keep that model.

### Current pack intent

| # | Pack | BPM | Arrangement / lead |
| --- | --- | --- | --- |
| 0 | TECHNO | 130 | Four-on-the-floor, rolling 16th hats, acid 303 bass, Am7 rave stabs, wide poly lead. |
| 1 | HOUSE | 124 | TIGHT kit, offbeat Am9–Fmaj9–Dm9–G13 rootless stabs, octave/fifth pumping bass, warm PWM organ lead. |
| 2 | BOSSA | 96 | Four-bar descending fifths, rootless 3rd/7th/9th PHYS nylon comping, TRI upright bass, DEEP KIT brushes + 3-2 clave, PHYS lead. |
| 3 | ROCK | 120 | True 1/16 grid (16 steps = one 4/4 bar): DEEP kit backbeat, one power chord per bar (A5–G5–D5–A5 base, 4-bar progressions), SUB bass eighths, one driven saw lead. |

## Audio iteration

Use the real DSP on the host; do not judge from code.

```sh
.opencode/skills/native-audio-critique/scripts/render.sh /tmp/pack.wav 2 20
LEAD=1 .opencode/skills/native-audio-critique/scripts/render.sh /tmp/pack_lead.wav 2 20
SOLO=3 .opencode/skills/native-audio-critique/scripts/render.sh /tmp/part.wav 2 20
```

Arguments are `OUT.wav PACK SECONDS`. `LEAD=1` adds a scratch melody on track 4;
`SOLO=1..4` mutes the others; `SECTION=n` renders evolution section 0..15;
`EVOLVE=1` advances sections at loop boundaries during the render. The wrapper
always recompiles the renderer, so it cannot silently render stale pack code.

Then ask the `native-audio` subagent with file paths only, a hard word budget,
and a request for `score /10`, top 3 ordered issues, and concrete fixes. Re-render
the smallest change and follow up in the **same subagent session**. Stop after
2–3 rounds or when the remaining issue is outside the pack's means.

Loudness is part of the pack contract, not a final mix tweak. `tests/loudness_test.c`
renders every pack's auto mix and default-lead mix and requires them to sit in the
same band (roughly -17 dBFS lead, -19 dBFS auto, peaks below -2.5 dBFS), then checks
all 16 evolution sections' auto mixes for the same band and peak limit. When a
pack is added, a lead is replaced, or a section changes, render it and adjust
`P_LEVEL`/`TRIM[][]` until the guard passes; do not make the test fit the mix.
`LEAD_IDX=n` renders one of the pack's other lead voices with the scratch melody.

Parameter meanings, level/time tables, and previous bossa values are in
`.opencode/skills/native-audio-critique/references/willware-audio-params.md`.

## Visual iteration

Use the real 240x240 renderer, not imagination.

```sh
./build.sh
.opencode/skills/visual-critique/scripts/capture.sh build/vis/k1 7200 \
  "1800:PLAY,2600:e2:4,3400:e3:4,4200:e4:4,5000:e5:4,5800:C4@100,6400:C4^"
.opencode/skills/visual-critique/scripts/sheet.py build/vis/k1/frames build/vis/k1/events.png \
  --events "1800:PLAY,2600:K1,3400:K2,4200:K3,5000:K4,5800:KEY" --gif
```

`capture.sh OUTDIR MS [INPUT]` runs `fm1-live --shot MS --record frames
--lcd-only`; frames are every 16 ms and frame index × 16 is the timestamp.
`sheet.py` builds the labeled contact sheet that the `visual-critic` subagent
reads. Ask for `score /10`, top 3 issues tied to frame labels, and code-level
fixes by function name; then recapture and follow up in the same session.

The drawing functions, dirty-signature rules, input syntax, and budget notes are
in `.opencode/skills/visual-critique/references/willware-visual-code.md`.
Before changing scenes, colour, layout, or motion, read
`docs/h1-graphics-style.md` for the h1 style grammar and Willware visual priorities.
A 4 px sparkle is visible at 240x240; a 1 px detail usually is not.

## fm1-live controls and scripting

`FM1_BENCH_KEYS` / the capture script use absolute emulated milliseconds:
`ms:event,...`.

| Event | Meaning |
| --- | --- |
| `1800:PLAY` | press PLAY |
| `5800:C4@100`, `6400:C4^` | press / release C4 at velocity 100 |
| `2600:e2:4` | turn K1 four clicks |
| `1500:e0:8` | SELECT encoder |
| `3400:e1:4` | ALGORITHM encoder (lead in kid mode) |
| `6200:e6:4` | PRESETS encoder (pack) |

Input before ~400 ms is swallowed by the splash; start at 1200 ms or later.
`e2..e5` are K1..K4. Scripted `e6` (PRESETS/pack) was inert in fm1-live 0.6.0;
change the pack in the emulator window instead.

Laptop keys: `A W S E D F T G Y H U J K O L P ; '` = C4..F5, so `D`/`F` are
E4/F4 and `H`/`J` are A4/B4. `Z`/`X` octave, Space PLAY, Shift+Space REC, F3
records a WAV, Esc quits.

The firmware is rebuilt separately from the emulator: after `./build.sh`, restart
fm1-live (or use F4) so it loads the new `build/felucca.fwsc`.

## Known traps

- **`P_SDIV = 4` is 8T, not 1/16.** `N_DIV` is `{"1/4","1/8","1/16","1/32","8T",
  "16T", …}`, so index 4 is an eighth-note triplet. TECHNO, HOUSE and BOSSA run
  on that grid; ROCK's auto tracks deliberately use `P_SDIV = 2` (true 1/16) so
  its 16-step pattern is a real 4/4 rock bar. Changing any other pack to 2
  retimes its arrangement; audition and update goldens before doing it.
- **Fast close intervals need headroom.** The old ROCK lead used a FUZZ insert
  plus `P_DIST=70`; that intermodulated semitone pairs (E4/F4, A4/B4) into one
  buzz. The fix is `P_ITYPE=0`, `P_DIST=45`. Keep the drive moderate, or A/B the
  exact pair again.
- **Voices are shared.** `NVOICE=8` covers all four parts; a PHYS part has only 3
  voices. Missing notes are usually voice stealing, not mix. BOSSA's melodic
  mood (`mood == 6`) deliberately uses 2-note comping so its high melody notes
  do not steal the chord's upper note.
- **ROCK chords are true-1/16 power chords in guitar register.** The chord track
  uses preset 3 with tight dual saws (`P_E0=0`, `P_E2=64`, `P_E1=2`), cutoff
  74-82, low resonance, a little `P_E3` pick noise, fast pick attack, medium
  decay/sustain (`P_SUS=46`) and a HARD-clip INSERT with cab roll-off (`P_IB=76`)
  for amp crunch; roots are voiced an octave above the bass (`ww_power` gets
  `root+12`) with one power chord per 4/4 bar and accented downbeats against
  softer palm-muted 8ths. The clean mood uses a gentle SOFT insert. The ROCK
  lead keeps its own moderate drive (`P_DIST=48`) for close pairs.
- **One velocity per drum step.** All lanes on a step share velocity; balance
  quiet lanes with `P_LN0..P_LN7` and `ww_acc()`.
- **No true strum.** A step fires its notes together. Approximate with nudges,
  velocity contrast, varied stabs, or the arp.
- **Live lead is not the sequenced test lead.** `P_SGATE`, `P_SQNT`, and step
  nudges affect steps, not live keys.
- **Knob reactions scale with position.** Keep using `ww_anim_amt` (0..255) for
  size/density/speed and `ww_anim_dir` for direction. Do not reintroduce a fixed
  animation that replays the same burst at LO and HI.
- **Do not re-add the knob gloss dot.** The dimmed `WW_DOME_LT` disc was the gray
  artifact in every knob's upper-left quadrant; it has been removed.
- **K4 is a centered star spiral**, not a rocket. Reactions are centered at
  `(120, 86)` and drawn directly with `lcd_fill`.
- **Reset signatures after a full-screen reaction** (`ww_sig`/`ww_csig`), or the
  chrome and buddy will not come back. **Do not follow that with a full-screen
  `lcd_fill`:** on hardware it blanks the panel for ~77 ms and reads as the
  release flicker. `ww_draw_static(0)` cleans only the gaps/margins and lets the
  title, buddy, chips and knobs redraw themselves; reserve `ww_draw_static(1)` for
  the first draw or `ui.force`.
- **Keep redraws regional.** A full 240x240 redraw per frame is the usual cause
  of flicker and missed real-time audio. Test LCD timing with
  `FM1_LCD_TIMED=1` when checking a redraw path.

## Flashing

`tools/flash.sh` is the only supported path. It builds the latest package,
creates `build/.flash-venv` with `mido`/`python-rtmidi` on first use, checks the
connected FM-1, flashes, and verifies the identity. Use `--info` to only check,
`--no-build` for a package that is already current, and `--dry-run` to stop before
the write. The full workflow and recovery steps are in
`.opencode/skills/flash-fm1/SKILL.md`.

## Verification and git

- After a pack/DSP change: render the affected pack and listen before claiming it
  is better; run `tests/loudness_test.c` to keep pack and lead levels in band.
- After a drawing change: rebuild and capture a contact sheet before judging it.
  For release/redraw flicker, capture with `FM1_LCD_TIMED=1`.
- After a logic change: run `tests/quick.sh` (or at least the direct
  `willware_test` compile above).
- Change `tests/golden.txt` only for intentional sound changes, via
  `GOLDEN_UPDATE=1 sh tests/run_tests.sh`; never update goldens just to make a
  test pass.
- Commit in focused units. Never run `git push` without explicit confirmation in
  the current conversation, and state the remote/branch/commits being pushed.
  Afterward check `git status` and `git log --oneline origin/main..main`.
- Build outputs, emulator downloads, captures, and renders under `build/` are not
  committed.

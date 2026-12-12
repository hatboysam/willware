# Willware Plan

## Goal

Willware is firmware for the M-VAVE FM-1 synthesizer designed for very young kids.
Pick a style (Samba, Techno, K-Pop…), pick a preset pack (4 tracks, each a
different instrument, sequenced like a song), pick a lead instrument. 3 tracks
play automatically, the kid plays the 4th. Every key is in-scale, knobs evolve
the lead in constrained ways. UI is picture-first, no reading required.

## Base decisions (locked 2026-11-30)

- **Fork: `hatboysam/willware`** (fork of `hugelton/Felucca` @ `1.8.4` / `a099e11`),
  not FM1 Open.
  - Reason: multi-engine + `felucca-bsp` HAL, documented macOS/Docker build,
    host tests. Willware will be fully customized on top; other forks are
    steal-from references only (see below), not bases.
  - Local dir is wired to it: `main` tracks `origin/main`, submodules init'd
    (`firmware/bsp` @ `9670b5d`, `firmware/engines` @ `9a304aa`).
    Upstream lives at `upstream` → `hugelton/Felucca` (add on next fetch).
  - Layout: root `README.md` = Willware vision, `FELUCCA-README.md` = upstream
    README (Gnomad pattern), `PLAN.md` = this file. Keep Felucca tree otherwise
    untouched until M0 passes.
- **License inherits: GPL-3.0-only.** Felucca + engines + bsp obligations
  travel with any distribution (see `LICENSING.md` / `LICENSES/` pattern).
- **Build host: macOS + Docker.** JieLi toolchain is Linux x86-64 only;
  Felucca runs it in `linux/amd64` `debian:bookworm-slim` (Rosetta on Apple Silicon).
  Keep tree under `/Users` for Docker share.
- **Hardware: none yet.** All verification is emulator-only until an FM-1 is on hand.
  Keep `.fwsc` + `fm1_install.py` / rescue compatible from day one.

## Design inspirations (steal, don't fork)

Felucca lineage only. Willware UI/engine is custom, but copy what works:

- **Rainbow Mode** (`joshbartlettband-web/felucca-rainbow`): kid UI benchmark.
  What we like: picture-first friends/sounds/beats picker, every key color-coded,
  knobs do visible+audible things, bassline always in-key, volume cap/limiter,
  staff + FOLLOW/COPY games, `HOME+SAVE` escape to full synth. Copy the
  no-read patterns, not the friends/games content.
- **Polly** (`charlesvestal/fm1-polly` on `fm1-base` + `felucca-bsp`): band model.
  What we like: pick a style → 8-instrument band follows you, grooves A/B,
  progressions P1-16, songs S1-4 with fills/intro/ending, chord-follow with
  named chords. This is the template for our 3-auto-tracks + song/pack structure.
- **Aisling** (`stephencummins/fm1-aisling`, via AMB-1/DUB-1/NACHTFAHRT): generative layer.
  What we like: plays-itself drone + harps + lead, white keys scale-locked lead
  that answers your theme, black keys = hold-effects, pieces = preset packs with
  key/tempo/voices/arc, Journey/Day evolution. Reference for lead-quantize +
  answer + long-form variation without losing safety.
- **h1 / handy-1** (`jakehandy/h1` v0.4.0, MIT): the visual north star.
  What we like: every instrument is a **living, playable animation** (16 bespoke
  instruments, each with its own picture that moves with the notes), and
  **whimsical per-instrument knob names** (COZY: DUST/WOW/MUFFLE/SWAY). Adopt:
  evocative macro names per lead (done: ZING/FIZZ/ECHO/SPACE…), a distinct
  visual identity per instrument, and animation that reacts to playing. Roadmap
  below pushes toward bespoke per-instrument animation.
- **Sloop** (`isod89/sloop-fm1`): live-groovebox reference only.
  What we like: 3 synth + drums split, layers, song sections + quick chain.
  Too power-user to copy UI from; useful for sequencer/song-mode implementation notes.

All above are GPL-3.0; keep license attribution when copying (see `LICENSING.md` pattern).

## Toolchain prerequisites (macOS)

- Python 3 + `Pillow`, `fonttools` (UI font/icons rasterized at build time)
- Docker Desktop
- JieLi Linux toolchain: `tools/get_toolchain.sh` → `~/.jieli/toolchain`
- JieLi AC79 SDK `AC79NN_SDK_V1.2.1_2023-12-13` (only `cpu/wl82/tools`
  `uboot.boot`, `cfg_tool.bin`, `cfg/eq_cfg_hw.bin` used) → `~/fw-AC79_AIoT_SDK`
  - Sparse clone is enough, see Felucca `BUILDING.md`
- Optional: Node.js (installer/editor tests), Emscripten `emcc` (browser demo)

Expected outputs: `build/felucca.bin`, `build/loader/ota.bin`, `build/*.fwsc`.

---

## Milestone 0 — Hello World (before any Willware logic)

Goal: prove build → package → emulate loop end-to-end with zero product risk.

### 0.1 Unmodified build

Done (commit `e1f774d`, code byte-identical to upstream `a099e11`):

- [x] Fork checked out, submodules init'd.
- [x] Toolchain + AC79 SDK fetched (brew bypassed: `fribidi`+`libraqm` source-built
      to `~/.local/willware-deps`, Pillow compiled with `raqm: True`).
- [x] `./build.sh` → `build/felucca.bin` (518536 B) + `build/felucca.fwsc`
      (610286 B, identity `FM-1_900`).
- [x] `tests/quick.sh` smoke `fail=0` (package/storage/presets/input/MIDI).
- [ ] Full `tests/run_tests.sh` to green — deferred to nightly/CI gate (killed
      mid-run: too slow for iteration; was past UI renders with zero failures).
- [x] Docs baseline committed (`README.md`, `FELUCCA-README.md`, `PLAN.md`,
      `tests/quick.sh`). Never push to `upstream`.

Accept: reproducible artifacts on this Mac, no source edits.

### 0.2 Emulated boot — DONE (prebuilt `fm1-emu` 0.5.1, no local emu build)

- [x] `fm1-live --fwsc build/felucca.fwsc --shot/--bench` headless (2.3 MB macOS
      tarball; `fm1-live` + `fm1-emu` included; local `cargo build` skipped —
      needs rustup ≥1.85 for edition2024).
- [x] Captured: LCD frames (`build/emu_smoke/frame_*.png`, 240x240) + boot log +
      `build/emu_smoke/sound_check.wav` (MIDI ch1/2 + C4 key + encoder, peak 7690).
- [x] Input lesson: notes before ~400 ms are swallowed by the splash
      (`kb_boot_hold`, `main.c`/`seq.c`); first silent runs used t=100 ms.
      Send input at t≥1000 ms. `FM1_BENCH_KEYS` syntax confirmed in
      `fm1-soc/src/script.rs::queue`.
- [x] Red herring closed: release `felucca-1.8.4.fwsc` (same 610286 B as our
      build — build reproduces release) and v1.7.0 were silent for the same
      too-early-input reason, not emu skew. Unknown-MMIO lines are benign.

Accept: stock Felucca boots (HOME/ANALOG ACID), makes sound, responds to input.

### 0.3 Trivial Willware touch (branch `willware-m0`, PR to `main`) — DONE

- [x] One-line change: `SPLASH_LINES[0]` in `firmware/src/ui_draw.c:1368`
      (`"Felucca"` → `"Willware"`; drawn by `draw_splash()`, called from `main.c:115`).
      Committed as `980fef8` on `willware-m0`.
- [x] `tests/quick.sh` green (`fail=0`) with the change; boot splash captured
      (`build/emu_smoke/splash_willware.png`): "Willware v1.8.4".
- [x] Environment note: CLT 15.3 update repointed `python3` 3.13 → 3.15, so
      Pillow/fonttools were rebuilt for 3.15 (same `~/.local/willware-deps` recipe).

Accept: edit → rebuild → re-verify loop proven. MVP may start.

---

## Milestone 1 — MVP

One style, one pack, 3 auto + 1 lead. Everything else is a non-goal.

Work breakdown (each verifiable in the fast loop + emu):

- **M1.1 Content pack — DONE.** `firmware/src/willware.c` (`ww_apply_pack`,
  `ww_boot` called from `main.c` after `autosave_boot`). Pack 0 "Techno" in
  A minor / 120 BPM: T1 DRUM (kick/clap/hats), T2 bass, T3 chords auto-loop;
  T4 lead live-only, `QNT SNAP` + `MPEN` so all 27 keys are in key.
  `tests/willware_test.c` (in `quick.sh` smoke): 3 auto tracks non-empty, lead
  empty, 27/27 keys in scale, lead selected. Emu: auto-only peak 10811; with
  keys peak 10840 (`build/emu_smoke/willware_playing.png`, track 4 SAW LEAD).
- **M1.2 Kid UI — DONE (first pass).** Full-screen screen drawn by `ww_ui_draw()`
  (in `willware.c`), called from `ui_draw_page()` before the normal page:
  WILLWARE title, play/stop shape, PACK tile, active LEAD tile, four macro bars.
  `ui_input()` masks page buttons in kid mode (only PLAY/REC/OCT reach the page
  logic) and forces keys to the lead. Emu: `build/emu_smoke/willware_kid_ui.png`,
  `willware_kid_playing.png`. Flicker fixed with change-signature redraw.
  Escape back to normal UI still TODO.
- **M1.3 Four safe macros — DONE.** K1–K4 -> lead `P_E4` CUT, `P_E5` RES, `P_DLY`,
  `P_REV`, clamped to safe ranges (`ww_macro_lo/hi`); bars mirror values.
- **M1.4 Visual personality (IN PROGRESS).** OP-1 / OP-Z style goofy animation:
  a character that bobs and mouths on the beat, blinks, and sleeps when stopped.
  Draw only the animated region, redraw on discrete state change (not per frame).
  Still no reading required.
  - Done: sway/arms/beat dots; key reactions (wide eyes, grin, hop, sparkles);
    per-lead **whimsical macro names** (ZING/FIZZ/ECHO/SPACE, GLOW/SWELL/HALO/
    SPACE, THUMP/BITE/DIRT/ECHO, SQUELCH/BITE/DIRT/ECHO, TWANG/RING/ECHO/SPACE…);
    per-lead **body shapes** (round / tall / wide / spiky); knob turns now pop
    the knob and make the character react in place (sparkles / wave / ripple /
    little rocket), no full-screen takeover.
  - Next (h1 direction): each *instrument* gets a bespoke little animation that
    reacts to its notes (strings vibrate, drums bounce, bells ring); pictogram
    tiles instead of PACK/LEAD text; a cast of characters, one per pack.
- **M1.5 Make it changeable.** PRESETS cycles lead voice (tile swaps); another
  control cycles packs. Then escape combo back to full Felucca.
- **M1.6 Kid-proxy acceptance.** Scripted 60 s mash in emu: audio never
  silent/clipped/hung; lead in-scale; UI returns to playing.

### Explicitly deferred (user call 2026-12-02)

- **Boot persistence** of last pack/lead: not important until a late milestone.
- **Beat variation / evolution**: each pack should vary the backing beat over
  time (fills, variations) or even an evolving mode so it is less repetitive.
  Later milestone (after the UI/UX pass), not MVP-blocking.

### Scope

- **Content:** 1 style (e.g. Techno), 1 preset pack: drums / bass / chords (auto-loop)
  + lead (live). Fixed tempo, fixed key.
- **Lead safety:** quantize all 27 keys to song pentatonic. Octave fixed.
- **Knobs:** K1–K4 = clamped macros only (e.g. Bright / Wobble / Echo / Fun).
  No full synth editing in MVP.
- **UI:** picture picker for style/pack/lead + bottom knob hint bar.
  Playable with no reading.
- **State:** PLAY/STOP, loop stays in sync, last selection persists in flash
  (`FELUCCA_FLASH=1` path).

### Non-goals

Multiple styles/packs, DX7 import, step editing, MIDI out, lessons app,
advanced mode, USB audio, Bluetooth.

### MVP acceptance (kid proxy)

- Random 60s mash (keys + knobs) in emu: audio never silent/clipped/hung,
  lead notes 100% in-scale, UI always returns to playing state.
- Reboot emu: last pack/lead restored from flash.
- Screenshots + WAV archived as golden references.

---

## Verification loop (no hardware)

Firmware is unusual: real-time audio, flash wear, brick risk. Layers:

1. **Build gate:** `./build.sh` must exit clean, `.fwsc` hash recorded.
2. **Host unit tests:** `tests/run_tests.sh` + new pure-C tests for:
   - scale quantizer (all MIDI notes → in-scale set)
   - pack loader (4 tracks valid, 3 auto / 1 lead split)
   - knob clamp (macro outputs within safe range)
   Runs natively on mac, no device needed.
3. **Emulator as hardware:**
   - `fm1-live --fwsc build/*.fwsc --shot` → WAV + LCD dumps
   - scripted input playback, assert sound + screen deltas
   - `web/emu/` browser demo for quick visual checks
4. **Golden files:** checked-in screenshots + short WAVs. Diff on CI,
   human listen on change.
5. **Install-ready:** keep `fm1pkg.py` / `fm1_install.py` / rescue flow intact
   so first real flash is low-risk. Document rollback to stock V15/V16.

CI per commit: Docker build → host tests → emu smoke (`--shot` + mash script)
→ upload `.fwsc` + PNG + WAV.

Fast loop (local iteration): `tests/quick.sh [test ...]` (default `smoke` =
package + storage + presets + input + MIDI parser, ~30 s after incremental
`./build.sh`). `tests/quick.sh chord` compiles + runs one area test with the
runner's flags. Full `tests/run_tests.sh` stays the gate (once per baseline,
then nightly/CI + before merging to main); fixture/arg tests (slice, adpcm,
fuzz counts) only run there.

Toolchain note (macOS): Homebrew `pillow` currently wants 32 formulae from
source + CLT 16.2, so brew is bypassed: `fribidi` + `libraqm` built from source
to `~/.local/willware-deps`, Pillow compiled against them (`raqm: True`
confirmed). Revisit if Homebrew ships a Sonoma bottle for pillow again.

## Next after MVP (not started)

- 2nd style/pack, lead instrument picker, tempo control
- Real FM-1 smoke test + latency/battery check
- Kid playtest protocol (1-minute “can play without help” test)
- Revisit forks for V2 features (Rainbow games/staff, Polly songs, Aisling Journey/Day)
- "Play a song" mode: whichever key is hit plays the next note of a known melody
  (guided, no fail state; pick a few kid-friendly tunes)

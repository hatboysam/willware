# h1 graphics & style reference

Reference notes from a deep read of [h1 / handy-1](https://github.com/jakehandy/h1) v0.4.0 (MIT) and a comparison
against Willware's current kid UI. Read this before changing Willware's scenes, character, layout, colour, motion,
or knob reactions.

The short version: **h1 treats the 240×240 screen as an instrument canvas. Willware treats it as a kid-friendly
dashboard with a scene inside it.** h1's graphics feel premium because art direction, a real ink/vector renderer,
music-driven motion, and a fast full-frame presentation pipeline were designed together. We can borrow the style
grammar without copying the feature set or the 16-instrument scope.

## Willware adaptation (important)

h1's strict single-ink look is a reference, not a rule for Willware. Willware is for very young children:

- **Be direct and concrete, not abstract.** Use big, instantly recognisable subjects and actions (cat, lamp, mug,
  rain, guitar, wheels, stars). Avoid art that needs interpretation or visual metaphor explained in words.
- **Use a small scene palette, not monochrome.** Three to five base colours on a dark background is enough for
  unity; it keeps Willware's cheerful colour without the rainbow of flat RGB constants.
- **Reserve 1–2 bright accent colours for musical bursts.** Notes, key presses, and knob turns can flash or pop
  in a contrasting accent colour (window lights, sparks, rings, character blush, short trails). The base palette
  stays calm; the accent bursts are the reward and the feedback.
- **Keep the cause and effect obvious.** A note should visibly do something; a knob should visibly change a
  physical thing. A child should understand it in the first second without reading.

## Style rules at a glance

1. **A small cohesive palette on a dark background.** Use a dominant colour family with 3–5 base colours; reserve
   1–2 bright accent colours for note/knob bursts. Build tonal ramps within the scene rather than flat RGB
   constants everywhere. (h1 uses one ink; Willware can use a few.)
2. **Full-bleed scene, not a framed box.** Let the world own the screen and bleed off the edges.
3. **Thin linework for the world, solid silhouettes for the hero.** The hero reads first; detail recedes.
4. **Asymmetric, stage-like composition.** Two or three horizontal anchors, lots of negative space; the dark
   background is a material, not empty space.
5. **Specific, lived-in props tell the story.** A few recognisable objects imply a place and match the sound.
6. **Silhouette-first character design.** Two or three signature features, no face required; calm posture, subtle
   motion.
7. **Ambient motion everywhere; bigger reactions reserved for notes and knobs.** Slow, low-amplitude life beats
   constant bouncing.
8. **Knobs change physical things in the scene.** Each macro should be a visual metaphor for the sound, not a
   generic overlay.
9. **One small hidden surprise.** Reward curiosity without tutorials or text.
10. **UI gets out of the way.** No permanent title/chips/labels over the art; flash the name, fade the HUD.
11. **Direct, concrete, kid-readable imagery.** Big recognisable subjects, clear cause and effect, no abstract
    geometry that needs explaining; use accent-colour bursts to make musical input obvious.

## 1. What makes h1's graphics land

### 1.1 Every instrument is a full-bleed illustrated world

h1 has 16 instruments. Each owns the entire 240×240 screen:

- **COZY**: a warm room with a cat on the windowsill, city lights, lamp, record player, mug, books and weather.
- **TIDE**: a moonlit sea with layered waves, glints, rain and a hidden eye in the abyss.
- **ORBIT**: a starfield with a central object that changes with the algorithm and objects thrown past on notes.
- **KOI**: a green pond with fish, lily pads, ripples, lotus, rain and a hidden frog.
- **BARD**: a gold illuminated manuscript with lute, harp, sun, moon and castle.
- **TURBO**: a purple synthwave highway.
- **TILT**: an orange pinball table built from drums.
- **PLUNK**: a blue garden pond with a steel tongue drum and lantern.

The art is not a skin on a synth UI. Each `core/inst_*.c` file defines the sound engine and the picture together:
`InstDef` holds name, ink colour, four knob names, eight algorithm names, defaults, gain, and `block` / `note` /
`render` / `post` / `draw`. Instrument files are 300–1,280 lines each; much of that is picture and motion.

### 1.2 A real ink-and-palette renderer

h1 draws into a full **240×240 8-bit intensity framebuffer**. Ink 0 is black, 255 is full ink. A **256-entry
palette** maps ink to RGB565 for one instrument colour, with a brightness control. That gives every instrument a
cohesive single-hue look with smooth shading.

`core/gfx.c` (~983 lines) is a genuine 2D engine:

- Anti-aliased lines with round caps, discs, rings, ellipses, arcs, filled convex polygons, vertical-gradient
  fills (`g_fillv`), column spans (`g_vspan`)
- Soft light: `g_glow`, tapered `g_beam`, `g_comet`
- 4×4 Bayer dithering for faint gradients so they do not band on the 16-bit panel
- `G_MAX`, `G_ADD`, `G_PAINT` compositing, plus `g_dim`, `g_origin`, and `g_fade` for depth/trails
- A `g_bed` 1-bit mask so a thick “eraser” cord clears a path through a tangle once, not stroke by stroke
- A vector stroke font with chamfered corners; instrument names flash in at 78 px on entry
- Performance-aware line scan: floats for setup, integer stepping per pixel; tested against a float reference to
  within 1/255 ink

The README images are 2× host renders (480×480); the device is 240×240, but the underlying vector/AA art still
reads cleanly at 240.

### 1.3 The picture is wired to the music

h1's `Vis` snapshot gives each instrument's `draw()` real musical state:

- Per-voice `on`, `gate`, `note`, `velocity`, `serial`, `pitch`, `env`, `age`
- Output `level`, LFO, beat phase, note-on count, last pitch, “hand-played” count
- Scope buffer, eased knob values `k[4]`, algorithm crossfade `algo_prev` / `algo_t`, RNG
- Real frame `dt`, so springs and eased followers are frame-rate independent

Concrete examples:

- **COZY**: each note lights a town window by pitch class, flicks the cat's ear, spawns a lightning bolt in storm
  weather, and nudges the record player. Knobs literally change the room: DUST adds motes in the lamp light, WOW
  warps the record and arm, MUFFLE closes the curtains, SWAY swings the lamp.
- **TIDE**: each sounding voice swells the wave under its pitch; STORM adds rain rings; ABYSS bends the waves
  around a hole and opens an eye that narrows with level.
- **ORBIT**: each note throws another object past the camera; the central object changes with the algorithm;
  SWEEP grows it, SPIN rolls the sky, SHIMMER adds stars, GRAVITY bends starlight.
- **KOI**: notes drop ripples and splashes; MALLET opens the lotus; five held notes wake a hidden frog.

There are ambient systems that run whether you play or not, algorithm crossfades, springs with
overshoot/settle, and hidden easter eggs tied to sound cues.

### 1.4 Choreography: the UI gets out of the way

On the home screen there is no permanent title bar, no PACK/LEAD chips, no labels over the art. The instrument
name flashes on entry, then fades; the knob HUD is a thin strip that appears when a knob is touched and fades
again. Settings pages are a separate, clean four-column layout. The screen is composed like a poster first.

### 1.5 Engineering makes full-screen art affordable

- h1 drives the panel at **60 MHz** (a full 240×240 frame is ~21 ms); the old 12 MHz setup takes ~77 ms.
- It redraws the full frame every frame into RAM, diffs against the previous frame in 8-pixel tiles, and sends
  only changed rectangles of at most 20 rows.
- Changed pixels are copied to a panel buffer; output bands are double-buffered and sent from inside the next
  frame's drawing via `G_POLL` / `h1_while_drawing`.
- Audio runs on the second core. The author measured 34→44 fps average on an FM-1 playing 16 notes/s, with the
  slowest setting going 12→28 fps when the second core was enabled.
- Draw/send/audio costs are measured; the graphics primitives have tests.

## 2. COZY case study: the cat by the window

COZY is the clearest statement of h1's style: not “cute cat” art with a synth UI around it, but a complete little
illustrated room that happens to be playable.

### 2.1 One-ink screenprint palette

The whole scene is warm orange (`#FFB08A`) on pure black. No second hue, no blue night sky, no green plant, no
gray shadows. Depth comes from ink intensity:

- Bright solid shapes for the cat, lamp shade, mug, record and plant pot
- Dim thin lines for curtains, rain, steam, books and record grooves
- Black for shadow and negative space

Why it works:

- Feels like a glowing screenprint, not pixel art.
- Instantly readable at 240×240 from across a room.
- Matches the sound: COZY is warm lo-fi keys; the screen is lamplight.

In code, `build_palette()` turns 0–255 ink levels into 256 shades of the instrument ink. `g_mode(G_PAINT)` with
zero alpha erases (crescent moon, clear raindrops, clean silhouettes).

**Willware adaptation:** keep the tonal discipline, not the monochrome. Use a small base palette (3–5 colours)
on a dark background, and let 1–2 bright accent colours pop for notes and knob turns. COZY's lesson is that a
restrained base makes the highlights feel special; Willware can get that contrast with a few hues instead of one.

### 2.2 Line vs. mass hierarchy

h1 mixes two drawing languages deliberately:

- **Thin linework** (~1–1.6 px, AA, round caps) for the world: window frame, mullions, curtains, rain, books,
  steam, record grooves, plant leaves, lamp cord.
- **Solid silhouettes** for emotional anchors: cat, lamp shade, mug, plant pot, record.

The cat has no outline; the shape is the cat. Filled masses read first, linework fills in the world second. That
hierarchy keeps the scene calm instead of busy.

### 2.3 Theatrical cutaway composition

The room is a dollhouse cross-section or mid-century poster, not realistic perspective:

- Everything sits on two or three horizontal anchors: windowsill, desk, top of the window.
- Objects bleed off screen edges: lamp cord off the top, desk off the right, tail below the sill. It feels like a
  slice of a larger room, not an icon in a box.
- Balance is asymmetric but stable: lamp and record player left, big window and cat right, mug and books along the
  bottom.
- Roughly two-thirds of the screen is black negative space. The black is the room, not emptiness.

### 2.4 Silhouette-first, faceless character

The cat is a round body, round head, two triangular ears and a curved tail, seen from behind. No eyes, nose or
whiskers.

- Reads instantly at tiny size.
- Cute without a detailed face.
- Looking out the window makes the cat a stand-in for the child; the child projects onto it.
- Pose is calm; the cat does not jump or mug for attention.

The tail hanging over the sill also breaks the window frame and leads the eye down to the desk.

### 2.5 Specific, lived-in props tell the story

Simple but specific: record player with concentric grooves and tonearm, mug with two curls of steam, four books
with one leaning, potted plant with uneven leaves, city skyline with small lit windows, rain on the glass.

Each object takes a handful of strokes, but together they say: *someone lives here, it is evening, music is
playing, it is raining outside.* The picture matches the instrument's mood. That is stronger art direction than a
generic music scene.

### 2.6 Hand-made variation inside vector precision

Not perfectly symmetrical or sterile: books lean at different angles, plant leaves vary in length, the record is
slightly warped, steam curls wander, rain and snow scatter unevenly. h1 gets this with deterministic hash
functions (`hsh`), not random noise, so the room looks hand-drawn but is stable frame to frame.

### 2.7 Motion is ambient and causal, not bouncy

The cat does not bounce on every beat. The scene has slow, continuous life:

- Steam curls and drifts.
- Dust motes float only inside the lamp cone.
- The record turns; with WOW it wobbles and the tonearm rides it.
- The hanging lamp swings on a spring, moving its light cone.
- The cat's ear flicks on each new note; its tail sways with the music.
- City windows light according to the pitch classes played.
- The window weather changes with the algorithm: rain, sunset birds, snow, moon, stars, fog, fireworks, storm
  lightning.
- The curtains close as MUFFLE is turned.

Motion is low-amplitude and gentle. Bigger events are saved for notes and knob turns. That restraint makes it
cozy instead of chaotic.

### 2.8 Knobs are physical metaphors

The four knobs are not shown as sliders or generic effects. Each changes a real thing in the room:

| Knob | Sound | Picture |
| --- | --- | --- |
| DUST | crackle and hiss | more motes drifting in the lamplight |
| WOW | the record is warped | the record wobbles and the arm rides it |
| MUFFLE | blanket over the speaker | the curtains draw closed |
| SWAY | tremolo, side to side | the lamp swings and the light moves |

The picture and the sound share the same metaphor. Turning a knob feels like changing the room, not opening a
menu.

### 2.9 A hidden, gentle surprise

Play the same note over and over and the plant on the sill walks a little farther each time, eventually falls off
the desk, triggers a small sound cue, and the cat's ear reacts. It is not explained, not required, and not
intrusive. It rewards curiosity and makes the room feel alive.

### 2.10 Art first, UI transient

No title bar, no PACK/LEAD chip, no label over the cat. The instrument name flashes large on entry and fades; the
knob HUD is a thin strip that appears on touch and gets out of the way. Picture first, control surface second.

### 2.11 Kid-friendly by restraint, not by being babyish

What makes it good for a young child is not just the cat:

- One warm colour and high contrast.
- Big, readable silhouettes.
- Familiar domestic objects: cat, lamp, record, mug, plant, rain.
- No text to read, no scary faces, no clutter.
- Slow, predictable motion.
- Clear cause and effect: play a note → a window lights, an ear flicks; turn a knob → the curtains move.
- A quiet mood that does not overstimulate.

It respects the child's attention instead of shouting at it.

## 3. The style DNA across h1

COZY is not a one-off. The same formula runs through the other instruments:

- **TIDE**: one blue ink, full-bleed sea and moon, hero silhouette, weather/water responding to notes.
- **ORBIT**: one pale-blue ink, full-screen starfield, central object changing with the algorithm.
- **KOI**: one green ink, full-screen pond with fish, pads, ripples, lotus and hidden frog.
- **BARD**: one gold ink, full-screen illuminated manuscript.
- **TURBO**: one purple ink, full-screen synthwave highway.
- **TILT**: one orange ink, full-screen pinball/drum table.

Reusable rules:

1. One dominant ink colour on black (h1's rule; for Willware, use one dominant colour family with a small
   supporting palette and reserve bright accents for musical bursts).
2. Full-bleed scene, not a framed box.
3. Thin linework for the world, solid silhouettes for the hero.
4. Asymmetric, stage-like composition with lots of negative space.
5. Specific everyday props that imply a story and match the sound.
6. A hero that reads as a silhouette and has one or two signature motions.
7. Ambient motion everywhere; bigger reactions reserved for notes and knobs.
8. Knobs change physical things in the scene, not generic overlays.
9. One small hidden surprise.
10. No permanent UI chrome over the art.

For Willware, add: **direct, concrete subjects for very young children**, a **small scene palette** rather than
strict monochrome, and **accent-colour bursts** triggered by notes/knobs so musical input is obvious and fun.

## 4. How Willware differs today

| Dimension | h1 | Willware today |
| --- | --- | --- |
| Screen model | Full 240×240 art every frame; 8-bit ink framebuffer; 256-colour palette | Fixed dashboard: 28 px title bar, 160×100 buddy or 200×118 scene, PACK/LEAD chips, 46 px knob strip. Art occupies ~28–41% of the screen. |
| Colour | One ink hue per instrument, 256 tonal levels, brightness control, AA and glows | ~30 fixed RGB565 constants; flat fills per object; no per-scene tonal ramp |
| Shapes | AA vector engine: lines, discs, rings, ellipses, polygons, gradients, glow, beam, comet, masks, stroke font | Integer `ww_disc`, `ww_ring`, rects, rrects, 1 px Bresenham lines. AA only on text and rrect corners. |
| Motion input | Per-voice envelopes/pitch/serial/velocity, level, LFO, scope, eased knobs, dt, RNG | `t`, beat `bob`/`sway`, `keys` boolean, `playing` boolean; periodic `t/90`, `ww_wave`; knob only via `ww_anim_amt` |
| Per-note feedback | Each note can spawn fish, ripples, stars, comets, balls, ear flicks, etc., keyed to pitch/velocity | Any key down produces the same grin/hop/sparkle; scenes do not know which key, velocity, or track |
| Knob feedback | Each knob changes the instrument's art directly (curtains, lotus, sky roll, central object, waves) | Shared four-kind overlay (sun/wobble/echo/star spiral) scaled by knob position; the scene underneath is unchanged |
| Content structure | 16 instruments, each its own full-screen world + sound + knobs + algorithms | 4 packs; 4 scenes (UFO, piano, guitar, dozer) plus shared buddy; leads often reuse a scene or fall back to the buddy |
| Chrome | Name flash and transient HUD; art first | Permanent WILLWARE title, text chips, knob labels; art always in a box |
| Pipeline | Full-frame draw + tile diff + ≤20-row rects + overlapped send + 60 MHz SPI + second-core audio | Dirty signatures: chrome on change, buddy/scene ~30 fps, strip ~30 fps while turning; 12 MHz SPI; no full framebuffer |
| Art direction | Layered narrative scenes, depth, negative space, ambient life, colour identity, hidden eggs | Clear, bright, readable kid vignettes with a friendly mascot; sparse, flat, centred objects |

**Willware target:** borrow h1's composition, line/mass hierarchy, ambient life, music-driven events, and transient
chrome, but keep Willware's kid-direct colour: 3–5 base colours per scene on a dark background, plus 1–2 bright
accent colours for note/knob bursts. Subjects should be concrete and instantly readable (cat, lamp, mug, rain,
guitar, wheels, stars), not abstract.

The core difference is philosophical:

- **h1 treats the screen as an instrument canvas.** The picture is a first-class part of the synth, and the
  renderer/pipeline were built so full-screen animation could be smooth.
- **Willware treats the screen as a kid-friendly dashboard with a scene in it.** The scene is a decorative window;
  chrome and labels are always present. Rendering is optimised around *not* redrawing: small canvas, flat RGB565
  primitives, dirty signatures, 12 MHz SPI. Art gets what is left after the UI layout.

That is why our screen reads as “cute app with icons” while h1 reads as “designed object.” It is not mainly a
talent difference; it is an architecture and art-direction difference.

## 5. What to keep from Willware

- Zero-reading kid UI, huge touch targets, strong contrast, clear colour-coded knobs.
- One consistent buddy and a small set of legible scenes; a 3-year-old understands it immediately.
- Low CPU/SPI load and a 12 MHz panel path that is safe on all units.
- Quick pack iteration; four genre arrangements fit in one small file.
- Recent knob reactions (magnitude-scaled, centered particle effects) already move in h1's direction.

h1 is a 16-instrument pro-ish synth with settings pages; Willware is a four-genre kid toy. Borrow the *approach*,
not the feature count.

## 6. Highest-leverage changes for Willware

Ranked by impact per effort, within the 240×240 / 12 MHz / RAM constraints:

1. **Make the scene the screen, and make chrome transient.** Expand the instrument world to full-bleed or
   near-full-bleed (e.g., 240×160 or full 240×240) and fade the PACK/LEAD chips and knob labels after a change.
   Flash the pack/lead name large on switch, like h1's name flash. Mostly layout and choreography, no new hardware.
2. **Give scenes a small base palette, accent bursts, and AA primitives.** Use 3–5 base colours plus 1–2 bright
   accent colours for note/knob bursts; add anti-aliased discs/rings/lines and a soft dithered glow. `ww_mix565`
   already exists; add coverage-based `ww_disc_aa` / `ww_ring_aa` / `ww_line_aa` / `ww_glow` on the existing
   canvas. This removes the flat-vector look while keeping Willware's cheerful colour.
3. **Feed the art real musical state, and make input pop in colour.** Build a small `ww_vis` snapshot per frame:
   note-on serial, pitch, velocity, per-track envelope/level, and current macro values. Each note can spawn a
   visible event at the right place/pitch and flash an accent colour; each macro directly drives the scene (ZING
   expands/brightens, FIZZ roughens, ECHO trails, SPACE parallax). Biggest “alive” factor for little RAM.
4. **Give each lead its own scene or scene variant.** Many leads currently share the buddy or one of four scenes.
   A scene template parameterised by lead (e.g., TECHNO: SAW=UFO, ACID=reactor/acid pool, RAVE=strobe,
   PLUCK=constellation) makes changing lead feel like changing instrument.
5. **Raise the transport ceiling selectively.** Test the panel at 60 MHz (h1 does; keep 12 MHz as a SAFE fallback),
   double-buffer the canvas, and/or adopt tile-dirty rectangles + overlapped send. Enabling our second core for
   audio (already built in, off by default) would also free CPU for richer drawing. Higher risk/hardware-facing;
   prototype with `FM1_LCD_TIMED=1` and a perf counter first.
6. **Add choreography, ambient life, and colour bursts.** Name flash, HUD fade, springs with `dt`, idle motion,
   and one hidden easter egg per scene tied to a musical gesture. Accent-colour pops on notes/knob turns should
   feel like a reward, not constant noise. Low effort, high delight.

Start with **#1 + #2** as a visual proof (full-bleed TECHNO/UFO scene in a small cohesive palette with AA, accent
bursts and a transient HUD), then wire **#3** so notes and knobs visibly drive it.

## 7. Implementation constraints and numbers

### Willware today

- `firmware/src/willware.c`: all packs, lead voicing, kid UI, scenes, reactions.
- `firmware/src/gfx.c`: small canvas renderer, `CV_MAX = 240 * 124` (29,760 px RGB565 ≈ 59.5 KB), no full
  framebuffer. AA text/rrect corners; flat integer shapes otherwise.
- `firmware/src/lcd.c`: `LCD_BAUD 4` = 12 MHz SPI; a full 240×240 transfer is ~77 ms.
- Layout: title 240×28 at `(0,0)`; buddy 160×100 at `(40,34)`; scenes 200×118 at `(20,26)`; chips 108×34 at
  `(8,148)` / `(124,148)`; knob strip 240×46 at `(0,190)`.
- Scene inputs: `t`, `bob`, `sway`, `keys` (any key down), `playing`; knob reactions use `ww_anim_amt` and
  `ww_anim_dir`; reactions are four shared overlays (sun, wobble, echo, star spiral) centered at `(120,86)` for
  650 ms.
- Scenes: UFO (TECHNO / SAW LEAD), piano (SINE KEY), guitar (BOSSA / PLUCK), dozer (ROCK); other leads fall back
  to the shared buddy with shape chosen by preset.
- Build memory readout: RAM `.data+.bss` ~60 KB of 72 KB; pool ~325 KB of 368 KB used (~43 KB free).
  A full 8-bit 240×240 framebuffer (57.6 KB) plus a previous-frame copy (57.6 KB) does **not** fit without
  freeing RAM. A 4-bit 240×160 scene buffer (~19.2 KB) or 8-bit 160×100 (~16 KB) would fit; a 240×124 8-bit
  buffer is ~29.8 KB.
- `FELUCCA_CPU2` is built in but the second core is off by default (`MENU > SYSTEM > 2ND CORE`).
- Use `FM1_LCD_TIMED=1` with `capture.sh` when checking redraw timing/flicker.

### h1 reference numbers

- `core/gfx.c`: 240×240 8-bit framebuffer, 256-entry palette, AA primitives, dither, stroke font.
- `core/ui.c`: `build_palette()`, `ui_frame()`, `h1_present_begin()` / `h1_present_next()`; 8-pixel tiles,
  ≤20-row rectangles, gap merging, copy-to-panel.
- `app/app.c`: double-buffered bands, `send_some()` from `G_POLL`, 60 MHz default / 12 MHz SAFE, second core.
- `docs/ARCHITECTURE.md`: 34→44 fps average, slowest 12→28 with second core.
- `docs/img/cozy.png`: 480×480 2× host render; device screen is 240×240.

## 8. Checklist before/after a visual change

Before:

- [ ] Does this scene have a clear emotional/world theme, not just an object?
- [ ] Can it be described by one dominant ink colour + black?
- [ ] Is there a readable silhouette hero and 3–6 specific props?
- [ ] Does every macro change a physical thing in the scene?
- [ ] Will at least one thing move when idle, one on a note, one on a knob?
- [ ] Is the chrome transient or minimal enough that the art owns the screen?
- [ ] Is there a small, non-intrusive surprise?

After:

- [ ] Rebuild and capture with `capture.sh`; build a labeled sheet.
- [ ] Check at 240×240 (not only a 2× render).
- [ ] Check release/redraw paths with `FM1_LCD_TIMED=1`.
- [ ] Check the scene still reads with the knob HUD hidden.
- [ ] Run `tests/quick.sh`; keep loudness/UI tests green.

## 9. Source map

h1 v0.4.0 (cloned for reference; not part of this repo):

- `core/gfx.c`, `core/gfx.h` — ink framebuffer, AA primitives, dither, soft light, masks, stroke font.
- `core/h1.h`, `core/internal.h` — `Vis`, `InstDef`, voice/picture snapshot.
- `core/ui.c` — palette, home/name/HUD, settings pages, dirty-rect presentation.
- `core/inst_cozy.c` — COZY room, weather, cat, record, lamp, mug, books, plant easter egg.
- `core/inst_tide.c`, `inst_orbit.c`, `inst_koi.c`, `inst_bard.c`, `inst_turbo.c`, `inst_tilt.c`, … — other worlds.
- `app/app.c` — device presentation, band double-buffering, 60/12 MHz panel clock.
- `docs/ARCHITECTURE.md`, `docs/RESEARCH.md` — pipeline, frame rates, hardware notes.
- `docs/img/*.png` — 480×480 reference screenshots.

Willware:

- `firmware/src/willware.c` — scenes, buddy, layout, reactions, macros, packs.
- `firmware/src/gfx.c` — small canvas, AA text/rrect, flat primitives.
- `firmware/src/lcd.c` — 12 MHz SPI, `lcd_fill` / `lcd_blit` / `lcd_sync`.
- `firmware/src/ui_draw.c` — calls `ww_ui_draw()`.
- `tests/willware_test.c`, `tests/loudness_test.c` — structure/scale/polyphony and loudness guards.
- `.opencode/skills/visual-critique/` — capture, sheets, critic loop.

## 10. Copy-paste style brief for prompts/subagents

> Design Willware scenes as full-bleed illustrated worlds for very young children: big, concrete, instantly
> recognisable subjects and actions (cat, lamp, mug, rain, wheels, stars), not abstract imagery. Use a small
> cohesive base palette (3–5 colours) on a dark background, with 1–2 bright accent colours reserved for note and
> knob bursts. A strong silhouette hero, a few specific lived-in props, thin AA linework for the environment and
> solid shapes for focal objects, asymmetric stage composition with generous negative space, calm ambient motion
> plus clear note-driven and knob-driven events, and one small hidden surprise. No permanent UI chrome over the
> art; flash the name and fade the HUD. Every knob must change a physical thing in the scene, and every musical
> input should produce an obvious, colourful, kid-readable reaction. Keep it readable at 240×240 and gentle
> enough for a young child.

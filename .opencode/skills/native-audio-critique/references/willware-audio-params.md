# Willware / Felucca audio parameters

Mappings used when turning a listener's words into code. Values are stored parameter
indices, not physical units.

## Level (P_LEVEL)

`LEVEL_DB_X10[v] = -55.5 + (v - 1) * 0.5` dB for `v >= 1`; `0` is off.

| index | dB |
| --- | --- |
| 127 | +7.5 |
| 118 | +3.0 |
| 110 | -1.0 |
| 104 | -4.0 |
| 100 | -6.0 |
| 96 | -8.0 |
| 90 | -11.0 |

A "4 dB quieter" request is usually `118 -> 110` on the lead, or `104 -> 96` on a part.

## Time (P_ATK / P_DEC / P_REL, and some FX)

`TIME_MS_X10[v]` is the time in tenths of a millisecond.

| index | time |
| --- | --- |
| 4 | 1.3 ms |
| 10 | 2.1 ms |
| 20 | 4.3 ms |
| 30 | 8.8 ms |
| 34 | 11.8 ms |
| 46 | 26.1 ms |
| 60 | 77.6 ms |
| 86 | 511 ms |
| 100 | 1.31 s |

A ~12 ms attack is `P_ATK = 34`. A long plucked ring is often `P_REL = 88..100`.

## Nudge (human timing)

`NUDGE_DIV = 16`: one unit is 1/16 of a step. At 96 BPM a 1/16 step is ~156 ms, so
one nudge unit is ~9.8 ms; `+2` is ~20 ms. `step_set_nudge(&step, v)` stores `-8..+7`.

`P_SQNT` must be `0` or the sequencer ignores the nudge. Track `P_QUANT` is the *scale
snap* mode (e.g. `QN_SNAP` on the live lead), not timing; leave it alone.

## Sequencer helpers in `firmware/src/willware.c`

- `ww_note / ww_note1 / ww_chord` — write notes.
- `ww_addhit(t, step, mask)` — stack drum lanes.
- `ww_vel(t, step, v)` — velocity of the whole step (all lanes/notes).
- `ww_acc(t, step, mask)` — accent specific lanes; `ww_nacc` accents all notes.
- `ww_slide(t, step)` — slide a bass note.
- `step_set_nudge(&t->step[i], n)` — timing.
- `P_SLEN` loops the pattern; `NSTEP` is 64. `P_SDIV` is an `N_DIV` index: 2 = 1/16, 4 = 8T.
  TECHNO/HOUSE/BOSSA set 4 (eighth-note-triplet grid); ROCK's auto tracks set 2 so
  16 steps is a true 4/4 rock bar. The ARP copies the lead's `P_SDIV`.
- Each pack's auto tracks loop a 64-step phrase over 16 evolution sections (8 moods x
  2 passes) written by `ww_arrange(pack, sect)` / `ww_arr_<pack>()`. `SECTION=n` renders
  one section, `EVOLVE=1` advances at phrase boundaries; section 0 is the base groove.
  Keep each section within the loudness band and adjust `TRIM[][]` rather than hiding a
  loud section in the test.

## PHYS engine (`ENGI_PHYS`, 3 voices per part)

`E0 MODEL, E1 STRC, E2 BRIT, E3 DAMP, E4 POS, E5 ACC, E6 BOW, E7 EXC`.

- `BRIT` is the main brightness; the amp envelope's cutoff also adds `m.cutoff * 2`.
- `STRC` near the model's neutral point (structure ~15729) gives the least inharmonic
  "marimba" coloration; a high value adds dispersion.
- `POS > 0` subtracts a delayed burst, a comb filter. It can sound hollow/nasal; `0` is
  the plain burst.
- `DAMP` high = shorter, more plucked; low = longer, more organ-like sustain.
- Fallback when the lead still reads synthetic: use the comping tone's PHYS values
  (`E1 46, E2 50, E3 96, E4 44, E5 100`) and only shorten the ring.

## ANALOG engine

`E0 WAVE, E1 DTN, E2 MIX, E3 NOIS, E4 CUT, E5 RES, E6 DRV, E7 KTR`.

Waves: `0 SAW, 1 SQR, 2 TRI, 3 SIN, 4 PWM, 5 SYNC, 6 SUB`. For a round upright-ish bass:
`TRI`, `CUT` ~45, a little `NOIS`, low `DRV`. `P_FTYPE` picks LP/BP/HP.

## DRUM engine

`E0 KIT, E1 TUNE, E2 TONE, E3 DECY, E4 SNAP, E5 ACC, E6 KICK, E7 DRV`.
Kits: `0 DRUM KIT (STD)`, `1 DEEP KIT`, `2 TIGHT KIT`, `3 PERC KIT`. Model kits swap
lane 6 TOM -> CONGA, lane 7 RIM -> CLAVE, lane 8 BELL -> CYM.

Lanes `P_LN0..P_LN7`: KICK, SNARE, CLAP, HAT CL, HAT OP, TOM, RIM, BELL.

- A step's velocity is shared by every lane on that step. Raise a quiet lane with
  `P_LN*`; use `ww_acc` for a per-lane accent instead of changing step velocity.
- For bossa, DEEP KIT + short `DECY` + low `SNAP` + `RIM` (CLAVE) gives a wooden kit.

## Polyphony and budget

`NVOICE = 8` shared by the four parts; each PHYS part has only 3 voices. Three-note
PHYS chords plus a three-note PHYS lead plus bass already press the budget. When notes
disappear, check polyphony before blaming the mix.

## Traps that cost a round

- **Live lead is not the test melody.** The harness melody only judges tone/balance.
  `P_SGATE`, `P_SQNT`, and step nudges affect sequenced steps, not live keys.
- **One velocity per drum step.** You cannot balance kick and brush independently on the
  same step; use lane levels and accents.
- **No true strum.** A step fires all its notes together. Approximate with nudge, wider
  velocity contrast, varied stabs, or the arp; do not promise a real 10 ms strum.
- **The listener hears the mix.** If a part is accused, render `SOLO=n` before editing it.
- **Keep the previous WAV.** A/B in the same subagent session; do not re-describe v1.
- **The auto-only render matters.** A loud lead can hide comping and brush problems.

## Bossa pass reference

- Auto tracks: 1.5/10 -> 7/10. With lead: 4/10 -> 7.5/10.
- Biggest wins: 4-bar descending-fifths progression, rootless 3rd/7th/9th voicings,
  PHYS nylon comping, DEEP KIT brushes/clave, upright-style TRI bass.
- Lead values that finally read nylon: `E1 32, E2 42, E3 112, E4 0, E5 100`,
  `P_ATK 34`, `P_REL 88`, `P_SGATE 84`, `P_LEVEL 110`.

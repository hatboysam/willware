---
name: Native Audio Critique
description: Audition Willware/Felucca audio with the native-audio subagent, critique genre accuracy and mix, and iterate on firmware sound/pattern code using fast host A/B renders.
---

# Native Audio Critique

Use this to improve a Willware pack (or any Felucca DSP sound) by ear without hardware.
The loop is: **render the real DSP on the host → native-audio critique → smallest code
change → re-render → same-session A/B**. It is deliberately token-cheap: the listener gets
file paths and a strict word budget, never embedded audio or a long brief.

## When to use

- A pack sounds wrong for its genre, cheap, thin, stiff, or badly balanced.
- You changed `firmware/src/willware.c` (patterns, voicings, timbres, levels) and need a
  musical judgement, not just a unit test.
- You are comparing two variants and want an A/B verdict with a score.

## Prerequisites

- Run from the repo root (`/Users/samstern/Projects/willware`).
- `build/gen/felucca_tables.h` must exist (run `./build.sh` once).
- The `native-audio` subagent must be available (it listens to WAV/MP3).

## The loop

1. Render 15–30 seconds of the pack with the real DSP:

   ```sh
   .opencode/skills/native-audio-critique/scripts/render.sh /tmp/bossa_v1.wav 2 20
   LEAD=1 .opencode/skills/native-audio-critique/scripts/render.sh /tmp/bossa_v1_lead.wav 2 20
   ```

   Arguments: `OUT.wav PACK SECONDS`. `LEAD=1` adds a scratch melody on track 4 so the
   live lead tone can be judged; `SOLO=1..4` mutes the other tracks.

2. Ask the listener once. Use a hard budget and ask for ordered fixes:

   ```
   Listen to /tmp/bossa_v1_lead.wav and /tmp/bossa_v1.wav, a 20 s loop of a kid-facing
   BOSSA NOVA pack (96 BPM: nylon comping, upright bass, brushes).
   Reply <=180 words:
   - VERDICT: does it read as the genre? score /10.
   - TOP 3 things that break it (groove/timing, harmony/bass, timbre/mix).
   - 3 concrete fixes, ordered, each tied to what you heard.
   No praise padding.
   ```

3. Implement the highest-impact fix only, in the smallest place:
   - Pattern/voicing/timing → `firmware/src/willware.c`, the pack's branch in `ww_apply_pack`.
   - Lead timbre/level → `ww_lead_voice` (and its pack branch).
   - Engine character → the preset's `P_E0..P_E7` values.
   - Global balance → track `P_LEVEL`, sends, drum lane `P_LN0..P_LN7`.

4. Re-render and send the **same subagent session** a follow-up. It remembers the previous
   take, so you only send the new path:

   ```
   Same session, revised version. Listen to /tmp/bossa_v2_lead.wav vs v1 in memory.
   Reply <=120 words: score /10, did <change> land, and the one glaring issue left.
   ```

5. Repeat at most 2–3 times. Stop when the score plateaus or the remaining fix is outside the
   pack's means (e.g. true per-note strum is not supported by a step).

## Token-efficiency rules

- One critique per iteration. Never ask for a general essay.
- Always ask for **score /10**, **top 3 ordered**, and **whether a fix is mixing-only**.
- Use the same `sessionID` for every A/B in a run.
- Render only the pack under test; 20 s is enough. Do not render every preset.
- Prefer the two-file pair (auto-only + scratch lead) so lead balance and groove are separable.
- Ask for the single most glaring remaining issue once you are near done; do not reopen the mix.

## Parameter cheat sheet

See `references/willware-audio-params.md` for the mappings used in the bossa pass:
level dB, attack time, nudge units, PHYS/ANALOG/drum parameter meanings, polyphony limits,
and the traps that cost a round (per-step velocity shared by all drum lanes, no true strum,
live lead vs sequenced test lead).

## Files

- `scripts/ww_render.c` — host renderer for any Willware pack.
- `scripts/render.sh` — compile + run wrapper.
- `references/willware-audio-params.md` — parameter maps and lessons learned.

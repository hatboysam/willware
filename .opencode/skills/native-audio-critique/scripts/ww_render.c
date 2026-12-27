/* SPDX-License-Identifier: GPL-3.0-only
 * Scratch host renderer for Willware packs: the real Felucca DSP through tests/hostsim.c.
 *   ww_render OUT.wav [PACK] [SECONDS]
 * env: LEAD=1  a scratch bossa-ish melody on track 4 (judge the live lead tone)
 *      LEAD_IDX=n  use the pack's nth lead voice (0..nleads-1) with LEAD=1
 *      SOLO=n  mute the other tracks (1 drums, 2 bass, 3 chords, 4 lead)
 *      SECTION=n  render evolution section 0..15
 *      EVOLVE=1  advance the evolution at loop boundaries while rendering
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define main hostsim_main
#include "tests/hostsim.c"
#undef main
#define WILLWARE_NO_UI 1
#include "firmware/src/willware.c"

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "ww.wav";
    int pack = argc > 2 ? atoi(argv[2]) : 2;
    int secs = argc > 3 ? atoi(argv[3]) : 20;
    int solo = getenv("SOLO") ? atoi(getenv("SOLO")) : 0;
    int lead_idx = getenv("LEAD_IDX") ? atoi(getenv("LEAD_IDX")) : -1;
    int section = getenv("SECTION") ? atoi(getenv("SECTION")) : -1;
    int evolve = getenv("EVOLVE") ? 1 : 0;
    uint32_t f, i, frames;
    FILE *w;

    host_tracks_init();
    ww_apply_pack((uint8_t)pack);
    for (i = 0; i < NTRK; i++) {
        trk[i].engine = trk[i].eng_req;
        eng_mem_claim(&trk[i]);
    }

    if (lead_idx >= 0) {                     /* one of the pack's own leads, not the default */
        const ww_packdef_t *pd = &ww_packs[ww_pack];
        ww_sound(&trk[3], pd->leng, pd->leads[lead_idx % pd->nleads]);
        ww_lead_voice(&trk[3]);
        trk[3].engine = trk[3].eng_req;
        eng_mem_claim(&trk[3]);
    }

    if (getenv("LEAD")) {                    /* a stand-in for a live player, not the pack */
        static const uint8_t MEL[32] = {
            76,0,0,72, 0,74,0,0, 72,0,69,0, 0,0,0,0,
            76,0,0,72, 0,74,0,0, 79,0,76,0, 74,0,72,0
        };
        trk[3].p[P_SQNT] = 0;                /* let the nudges play */
        for (i = 0; i < 32u && i < NSTEP; i++) {
            if (MEL[i]) {
                ww_note1(&trk[3], i, MEL[i]);
                step_set_nudge(&trk[3].step[i], (i & 1u) ? 3 : 2);
            }
        }
        trk[3].p[P_SLEN] = 32;
    }
    if (section >= 0)
        ww_evolve_apply((uint8_t)section);
    if (solo >= 1 && solo <= (int)NTRK)
        for (i = 0; i < NTRK; i++)
            if ((int)i + 1 != solo)
                trk[i].p[P_LEVEL] = 0;

    transport_req = 1;
    frames = FS * (uint32_t)secs;
    if (!(w = fopen(out, "wb"))) {
        perror(out);
        return 1;
    }
    wav_hdr(w, frames);
    for (f = 0; f < frames; f += CTL) {
        int32_t o[2 * CTL];
        mix_block(o, CTL);
        if (evolve)
            ww_evolve_poll();
        for (i = 0; i < CTL; i++)
            wav_put(w, o[2 * i], o[2 * i + 1]);
    }
    fclose(w);
    printf("wrote %s (pack %d, %d s%s%s)\n", out, pack, secs,
           getenv("LEAD") ? ", lead" : "", solo ? ", solo" : "");
    return 0;
}

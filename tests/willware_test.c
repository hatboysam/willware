/* SPDX-License-Identifier: GPL-3.0-only
 * Willware content pack: structure + lead scale-lock, host-side (no hardware).
 */
#include <assert.h>
#include <stdio.h>

#define main hostsim_main
#include "hostsim.c"
#undef main
#define WILLWARE_NO_UI 1
#include "../firmware/src/willware.c"

static int in_scale(const track_t *t, int n)
{
    /* MPEN mask, as seq.c SCALE_MASK[6] */
    static const uint16_t mask = (1 << 0) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 10);
    return (mask >> ((n - t->p[P_ROOT] + 120) % 12)) & 1;
}

int main(void)
{
    uint32_t k, p;
    ww_apply_pack(0);

    /* 4 tracks: drums / bass / chords auto, lead live */
    assert(trk[0].eng_req == ENGI_DRUM);
    assert(trk[1].eng_req == 0);
    assert(trk[2].eng_req == 0);
    assert(trk[3].eng_req == 0);

    /* the three auto tracks have notes; the lead has none (live only) */
    {
        int nd = 0, nb = 0, nc = 0;
        for (uint32_t s = 0; s < NSTEP; s++) {
            if (trk[0].step[s].hit) nd++;
            if (trk[1].step[s].n) nb++;
            if (trk[2].step[s].n) nc++;
            assert(trk[3].step[s].n == 0 && trk[3].step[s].hit == 0);
        }
        assert(nd >= 4 && nb >= 4 && nc >= 2);
    }
    assert(trk[1].step[2].n == 1 && trk[2].step[4].n == 3);

    /* the lead is selected and every one of the 27 keys lands in scale */
    assert(song.sel == WW_LEAD_TRK);
    assert(trk[3].p[P_QUANT] == QN_SNAP);
    for (k = 0; k < 27u; k++) {
        int n = (int)kb_map(&trk[3], k);
        assert(in_scale(&trk[3], n));
    }

    /* tempo and per-track lengths are set: the three auto parts play a 64-step phrase */
    assert(song.g[G_BPM] == 130);
    assert(trk[0].p[P_SLEN] == 64 && trk[1].p[P_SLEN] == 64 && trk[2].p[P_SLEN] == 64);
    assert(trk[3].p[P_SLEN] == 16);

    /* non-electronic pack: SAMBA, slower, acoustic lead from its own list */
    ww_apply_pack(2);
    assert(song.g[G_BPM] == 96);
    assert(trk[3].preset == ww_packs[2].leads[ww_packs[2].def]);
    assert(trk[3].p[P_VOICE] == V_POLY);
    for (k = 0; k < 27u; k++)
        assert(in_scale(&trk[3], (int)kb_map(&trk[3], k)));

    /* ROCK: true 1/16 grid so 16 steps = one 4/4 bar; its own lead, still scale-locked */
    ww_apply_pack(3);
    assert(song.g[G_BPM] == 120);
    assert(trk[0].p[P_SDIV] == 2 && trk[1].p[P_SDIV] == 2 && trk[2].p[P_SDIV] == 2);
    assert(trk[3].preset == ww_packs[3].leads[ww_packs[3].def]);
    for (k = 0; k < 27u; k++)
        assert(in_scale(&trk[3], (int)kb_map(&trk[3], k)));

    /* without chord mode every pack's lead is true poly; ARP starts on the song's step grid */
    for (p = 0; p < WW_NPACK; p++) {
        uint32_t j;
        ww_apply_pack((uint8_t)p);
        for (j = 0; j < ww_packs[p].nleads; j++) {
            ww_sound(&trk[3], ww_packs[p].leng, ww_packs[p].leads[j]);
            ww_lead_voice(&trk[3]);
            assert(trk[3].p[P_VOICE] == V_POLY && trk[3].p[P_CHRD] == 0);
        }
        ww_apply_pack((uint8_t)p);
        assert(trk[3].p[P_VOICE] == V_POLY && trk[3].p[P_CHRD] == 0);
        ww_arp_toggle();
        assert(trk[3].p[P_ARATE] == trk[3].p[P_SDIV]);
        ww_arp_toggle();
        ww_chord_toggle();
        assert(trk[3].p[P_CHRD] == 1 && trk[3].p[P_VOICE] == V_POLY);
        ww_chord_toggle();
        assert(trk[3].p[P_CHRD] == 0 && trk[3].p[P_VOICE] == V_POLY);
    }

    /* every pack's 16 evolution sections have drums, bass and chords, leave the lead empty and stay playable */
    for (p = 0; p < WW_NPACK; p++) {
        uint32_t s;
        ww_apply_pack((uint8_t)p);
        assert(ww_evo_sect == 0);
        for (s = 0; s < WW_EVO_SECTIONS; s++) {
            int nd = 0, nb = 0, nc = 0, j;
            ww_evolve_apply((uint8_t)s);
            assert(ww_evo_sect == s);
            assert(trk[0].p[P_SLEN] == 64 && trk[1].p[P_SLEN] == 64 && trk[2].p[P_SLEN] == 64);
            for (j = 0; j < 64; j++) {
                uint32_t k;
                if (trk[0].step[j].hit) nd++;
                if (trk[1].step[j].n) {
                    nb++;
                    assert(trk[1].step[j].n == 1);
                    assert(trk[1].step[j].note[0] >= 24 && trk[1].step[j].note[0] <= 96);
                }
                if (trk[2].step[j].n) {
                    nc++;
                    assert(trk[2].step[j].n <= 4);
                    for (k = 0; k < trk[2].step[j].n; k++)
                        assert(trk[2].step[j].note[k] >= 24 && trk[2].step[j].note[k] <= 96);
                }
                assert(trk[3].step[j].n == 0 && trk[3].step[j].hit == 0);
            }
            assert(nd >= 4 && nb >= 4 && nc >= 2);
        }
    }

    /* loop-boundary polling advances one section per phrase and resets on stop or pack change */
    ww_apply_pack(0);
    song.playing = 1;
    trk[0].seq_idx = 63;
    ww_evolve_poll();                   /* the sequencer's pre-roll index: not a loop yet */
    trk[0].seq_idx = 0;
    ww_evolve_poll();
    trk[0].seq_idx = 63;
    ww_evolve_poll();
    assert(ww_evo_sect == 0);
    trk[0].seq_idx = 0;
    ww_evolve_poll();
    assert(ww_evo_sect == 1);
    song.playing = 0;
    ww_evolve_poll();
    assert(ww_evo_sect == 0);
    ww_apply_pack(0);
    song.playing = 0;

    printf("willware: packs 0..3, 3 auto tracks + live scale-locked poly lead, 27/27 keys in scale, 16 evolving sections\n");
    return 0;
}

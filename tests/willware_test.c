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

    /* tempo and per-track lengths are set */
    assert(song.g[G_BPM] == 130);
    assert(trk[0].p[P_SLEN] == 16 && trk[3].p[P_SLEN] == 16);

    /* non-electronic pack: SAMBA, slower, acoustic lead from its own list */
    ww_apply_pack(2);
    assert(song.g[G_BPM] == 96);
    assert(trk[3].preset == ww_packs[2].leads[ww_packs[2].def]);
    assert(trk[3].p[P_VOICE] == V_POLY);
    for (k = 0; k < 27u; k++)
        assert(in_scale(&trk[3], (int)kb_map(&trk[3], k)));

    /* ROCK: new pack, 112 BPM, its own lead from its list, still scale-locked */
    ww_apply_pack(3);
    assert(song.g[G_BPM] == 120);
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

    printf("willware: packs 0..3, 3 auto tracks + live scale-locked poly lead, 27/27 keys in scale\n");
    return 0;
}

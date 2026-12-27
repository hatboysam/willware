/* SPDX-License-Identifier: GPL-3.0-only
 * Willware loudness guard: every pack's auto mix and live-lead mix must land
 * in the same rough band, so switching packs cannot blast or disappear.
 * Host-side only; the real DSP through tests/hostsim.c.
 */
#include <math.h>
#include <stdio.h>

#define main hostsim_main
#include "hostsim.c"
#undef main
#define WILLWARE_NO_UI 1
#include "../firmware/src/willware.c"

#define TARGET_LEAD   (-17.0)
#define TOL_LEAD      2.0
#define TARGET_AUTO   (-19.0)
#define TOL_AUTO      2.5
#define MAX_SPREAD    2.5
#define MAX_PEAK_DB   (-2.5)
#define LEAD_OVER_MIN 0.0
#define LEAD_OVER_MAX 4.5
#define SECONDS       8u
#define WARMUP_S      2u

typedef struct { double rms, peak; } loud_t;

static void lead_melody(void)
{
    static const uint8_t MEL[32] = {
        76,0,0,72, 0,74,0,0, 72,0,69,0, 0,0,0,0,
        76,0,0,72, 0,74,0,0, 79,0,76,0, 74,0,72,0
    };
    uint32_t i;
    trk[3].p[P_SQNT] = 0;                   /* let the nudges play */
    for (i = 0; i < 32u && i < NSTEP; i++) {
        if (MEL[i]) {
            ww_note1(&trk[3], i, MEL[i]);
            step_set_nudge(&trk[3].step[i], (i & 1u) ? 3 : 2);
        }
    }
    trk[3].p[P_SLEN] = 32;
}

static loud_t render_sect(uint8_t pack, uint8_t with_lead, int sect)
{
    uint32_t f, i, frames = FS * SECONDS, skip = FS * WARMUP_S, n = 0;
    double sum = 0.0;
    int32_t peak = 0;
    loud_t r;

    host_tracks_init();
    ww_apply_pack(pack);
    for (i = 0; i < NTRK; i++) {
        trk[i].engine = trk[i].eng_req;
        eng_mem_claim(&trk[i]);
    }
    if (sect >= 0)
        ww_evolve_apply((uint8_t)sect);
    if (with_lead)
        lead_melody();
    transport_req = 1;

    for (f = 0; f < frames; f += CTL) {
        int32_t o[2 * CTL];
        mix_block(o, CTL);
        if (f < skip)
            continue;
        for (i = 0; i < CTL; i++) {
            int32_t l = o[2 * i], rr = o[2 * i + 1];
            int32_t al = l < 0 ? -l : l, ar = rr < 0 ? -rr : rr;
            if (al > peak) peak = al;
            if (ar > peak) peak = ar;
            sum += (double)l * (double)l + (double)rr * (double)rr;
            n += 2;
        }
    }
    r.rms = 10.0 * log10((sum / (double)n) / (32768.0 * 32768.0));
    r.peak = 20.0 * log10((double)(peak ? peak : 1) / 32768.0);
    return r;
}

static loud_t render(uint8_t pack, uint8_t with_lead)
{
    return render_sect(pack, with_lead, -1);
}

int main(void)
{
    double lead[WW_NPACK], autos[WW_NPACK], lo, hi;
    uint32_t p, s;
    int bad = 0;

    for (p = 0; p < WW_NPACK; p++) {
        loud_t a = render((uint8_t)p, 0), l = render((uint8_t)p, 1);
        autos[p] = a.rms;
        lead[p] = l.rms;
        printf("loudness: %-6s auto %6.1f dBFS  lead %6.1f dBFS (+%.1f)  peak %6.1f dBFS\n",
               ww_packs[p].name, a.rms, l.rms, l.rms - a.rms, l.peak);
        if (l.rms < TARGET_LEAD - TOL_LEAD || l.rms > TARGET_LEAD + TOL_LEAD) {
            printf("loudness: %s lead mix %.1f dBFS is outside %.1f +/- %.1f\n",
                   ww_packs[p].name, l.rms, TARGET_LEAD, TOL_LEAD);
            bad = 1;
        }
        if (a.rms < TARGET_AUTO - TOL_AUTO || a.rms > TARGET_AUTO + TOL_AUTO) {
            printf("loudness: %s auto mix %.1f dBFS is outside %.1f +/- %.1f\n",
                   ww_packs[p].name, a.rms, TARGET_AUTO, TOL_AUTO);
            bad = 1;
        }
        if (l.peak > MAX_PEAK_DB) {
            printf("loudness: %s peaks at %.1f dBFS (limit %.1f)\n",
                   ww_packs[p].name, l.peak, MAX_PEAK_DB);
            bad = 1;
        }
        if (l.rms - a.rms < LEAD_OVER_MIN || l.rms - a.rms > LEAD_OVER_MAX) {
            printf("loudness: %s lead sits %.1f dB over the auto mix (want %.1f..%.1f)\n",
                   ww_packs[p].name, l.rms - a.rms, LEAD_OVER_MIN, LEAD_OVER_MAX);
            bad = 1;
        }
    }

    lo = hi = lead[0];
    for (p = 1; p < WW_NPACK; p++) {
        if (lead[p] < lo) lo = lead[p];
        if (lead[p] > hi) hi = lead[p];
    }
    if (hi - lo > MAX_SPREAD) {
        printf("loudness: lead mixes spread %.1f dB (limit %.1f)\n", hi - lo, MAX_SPREAD);
        bad = 1;
    }
    lo = hi = autos[0];
    for (p = 1; p < WW_NPACK; p++) {
        if (autos[p] < lo) lo = autos[p];
        if (autos[p] > hi) hi = autos[p];
    }
    if (hi - lo > MAX_SPREAD) {
        printf("loudness: auto mixes spread %.1f dB (limit %.1f)\n", hi - lo, MAX_SPREAD);
        bad = 1;
    }

    /* every evolution section's auto mix stays in the same band and never clips */
    for (p = 0; p < WW_NPACK; p++) {
        double slo = 99.0, shi = -99.0;
        for (s = 0; s < WW_EVO_SECTIONS; s++) {
            loud_t e = render_sect((uint8_t)p, 0, (int)s);
            if (e.rms < slo) slo = e.rms;
            if (e.rms > shi) shi = e.rms;
            if (e.rms < TARGET_AUTO - TOL_AUTO || e.rms > TARGET_AUTO + TOL_AUTO) {
                printf("loudness: %s section %u auto mix %.1f dBFS is outside %.1f +/- %.1f\n",
                       ww_packs[p].name, (unsigned)s, e.rms, TARGET_AUTO, TOL_AUTO);
                bad = 1;
            }
            if (e.peak > MAX_PEAK_DB) {
                printf("loudness: %s section %u peaks at %.1f dBFS (limit %.1f)\n",
                       ww_packs[p].name, (unsigned)s, e.peak, MAX_PEAK_DB);
                bad = 1;
            }
        }
        if (shi - slo > MAX_SPREAD + 0.5) {
            printf("loudness: %s sections spread %.1f dB (limit %.1f)\n",
                   ww_packs[p].name, shi - slo, MAX_SPREAD + 0.5);
            bad = 1;
        }
    }

    if (bad)
        return 1;
    printf("loudness: %u packs within %.1f dB, %u sections each, peaks below %.1f dBFS\n",
           (unsigned)WW_NPACK, MAX_SPREAD, (unsigned)WW_EVO_SECTIONS, MAX_PEAK_DB);
    return 0;
}

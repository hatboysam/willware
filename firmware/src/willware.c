/* SPDX-License-Identifier: GPL-3.0-only
 * Willware: kid-facing content packs on top of Felucca.
 * Included by felucca.c after ui.c (and by tests/willware_test.c after hostsim.c).
 * Self-contained: no ui.c statics, no IRQ calls, so the host test can drive it.
 *
 * A pack configures the four parts: drums / bass / chords play themselves, the
 * lead is live-only and scale-locked so every key is "the right note".
 */
#ifndef WILLWARE_OFF

#define WW_LEAD_TRK 3

/* clear a track's 64 steps without memset (host + firmware safe) */
static void ww_clear_steps(track_t *t)
{
    static const step_t z;
    uint32_t s;
    for (s = 0; s < NSTEP; s++)
        t->step[s] = z;
}

/* engine + preset values, mirroring ui.c apply_preset_to without load_begin/end or FM6 */
static void ww_sound(track_t *t, uint32_t eng, uint32_t pi)
{
    const engine_t *e = ENGINES[eng % NENGINES];
    uint32_t i;
    t->eng_req = (uint8_t)(eng % NENGINES);
    t->engine = t->eng_req;
    t->user = 0;
    if (!e->npresets) {
        t->preset = 0;
        return;
    }
    pi = pi % e->npresets;
    t->preset = (uint8_t)pi;
    for (i = 0; i < 8u; i++)
        t->p[P_E0 + i] = e->presets[pi].e[i];
    t->p[P_ATK] = e->presets[pi].env[0];
    t->p[P_DEC] = e->presets[pi].env[1];
    t->p[P_SUS] = e->presets[pi].env[2];
    t->p[P_REL] = e->presets[pi].env[3];
    t->p[P_ED_FLT] = e->presets[pi].fenv;
    t->p[P_VOICE] = e->presets[pi].mono ? V_LEGATO : V_POLY;
    for (i = 0; i < 4u; i++)
        t->p[P_DIST + i] = (int16_t)(e->presets[pi].fx[i] ? e->presets[pi].fx[i] - 1 : 0);
}

/* sane, deterministic common parameters for every pack track */
static void ww_common(track_t *t)
{
    t->p[P_LEVEL] = 100;
    t->p[P_PAN] = 0;
    t->p[P_MUTE] = 0;
    t->p[P_SLEN] = 16;
    t->p[P_SDIV] = 4;               /* 1/16 */
    t->p[P_SSWING] = 0;
    t->p[P_SGATE] = 64;
    t->p[P_VOICE] = V_POLY;
    t->p[P_GLIDE] = 0;
    t->p[P_DIST] = 0;
    t->p[P_CHOR] = 0;
    t->p[P_DLY] = 0;
    t->p[P_REV] = 0;
    t->p[P_ROOT] = 0;
    t->p[P_SCALE] = 0;              /* CHR */
    t->p[P_QUANT] = QN_OFF;
    t->p[P_TRANS] = 0;
    t->p[P_CHRD] = 0;
    t->p[P_VOIC] = 0;
    t->p[P_LSYNC] = 0;
    t->p[P_LTRIG] = 0;
    t->p[P_LPOL] = 0;
    t->p[P_SQNT] = 1;
}

static void ww_hits(track_t *t, uint32_t s, uint32_t mask)
{
    t->step[s].time = ST_NOTE;
    t->step[s].hit = (uint8_t)mask;
    t->step[s].vel = 110;
}

static void ww_note(track_t *t, uint32_t s, const uint8_t *notes, uint32_t n)
{
    uint32_t i;
    t->step[s].time = ST_NOTE;
    t->step[s].n = (uint8_t)n;
    t->step[s].vel = 96;
    for (i = 0; i < n && i < 4u; i++)
        t->step[s].note[i] = notes[i];
}

static void ww_note1(track_t *t, uint32_t s, uint8_t a)
{
    ww_note(t, s, &a, 1);
}

static void ww_chord(track_t *t, uint32_t s, uint8_t a, uint8_t b, uint8_t c)
{
    uint8_t v[3];
    v[0] = a; v[1] = b; v[2] = c;
    ww_note(t, s, v, 3);
}

/* pack 0: "Techno" in A minor, 120 BPM. drums/bass/chords loop; lead live + scale-locked. */
static void ww_apply_pack(uint8_t pack)
{
    track_t *d, *b, *c, *l;
    (void)pack;

    for (uint32_t i = 0; i < NTRK; i++) {
        ww_clear_steps(&trk[i]);
        ww_common(&trk[i]);
    }

    /* T1 drums: four-on-the-floor kick, clap on 2 & 4, offbeat hats */
    d = &trk[0];
    ww_sound(d, ENGI_DRUM, 0);
    d->p[P_LEVEL] = 110;
    ww_hits(d, 0, 0x1);  ww_hits(d, 4, 0x5);  ww_hits(d, 8, 0x1);  ww_hits(d, 12, 0x5);
    ww_hits(d, 2, 0x8);  ww_hits(d, 6, 0x8);  ww_hits(d, 10, 0x8); ww_hits(d, 14, 0x8);

    /* T2 bass: sparse root/fifth line (A2, A2, C3, G2) */
    b = &trk[1];
    ww_sound(b, 0 /* ANALOG */, 0);
    b->p[P_LEVEL] = 95;
    ww_note1(b, 0, 45); ww_note1(b, 4, 45); ww_note1(b, 8, 48); ww_note1(b, 12, 43);

    /* T3 chords: A minor triad held across the bar */
    c = &trk[2];
    ww_sound(c, 0 /* ANALOG */, 2);
    c->p[P_LEVEL] = 78;
    c->p[P_SGATE] = 120;
    ww_chord(c, 0, 57, 60, 64);
    ww_chord(c, 8, 57, 60, 64);

    /* T4 lead: live only, every key snapped into A minor pentatonic */
    l = &trk[3];
    ww_sound(l, 0 /* ANALOG */, 0);
    l->p[P_LEVEL] = 90;
    l->p[P_ROOT] = 9;               /* A */
    l->p[P_SCALE] = 6;              /* MPEN */
    l->p[P_QUANT] = QN_SNAP;        /* every key rounds into the scale */
    l->p[P_TRANS] = 0;

    song.g[G_BPM] = 120;
    song.g[G_SWING] = 0;
    song.g[G_CLOCK] = 0;
    song.sel = WW_LEAD_TRK;
}

/* boot hook: fm1_main calls this after autosave_boot */
static void ww_boot(void)
{
    ww_apply_pack(0);
}

#endif /* WILLWARE_OFF */

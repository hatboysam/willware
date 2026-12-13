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
/* each pack: name, tempo, its own genre-appropriate lead voices (preset indices
 * in its lead engine) and which of them is the default. Leads cycle within the
 * pack; leng is the engine those leads live in (0 = ANALOG, the default). */
#define WW_LEADS_MAX 4
typedef struct {
    const char *name;
    uint8_t bpm;
    uint8_t nleads;
    uint8_t leads[WW_LEADS_MAX];
    uint8_t def;
    uint8_t leng;
} ww_packdef_t;
static const ww_packdef_t ww_packs[] = {
    { "TECHNO", 130, 4, { 0 /*SAW LEAD*/, 4 /*ACID*/, 6 /*RAVE*/, 8 /*PLUCK*/ }, 0 },
    { "HOUSE",  124, 4, { 0 /*SAW LEAD*/, 5 /*SINE KEY*/, 3 /*PWM STR*/, 8 /*PLUCK*/ }, 2 },
    { "BOSSA",   96, 4, { 2 /*PHYS PLUCK*/, 8 /*HARP*/, 4 /*KALIMBA*/, 1 /*MARIMBA*/ }, 0, ENGI_PHYS },
    { "ROCK",   120, 1, { 0 /*SAW LEAD: e-guitar*/ }, 0 },
};
#define WW_NPACK ((uint8_t)(sizeof ww_packs / sizeof ww_packs[0]))
static uint8_t ww_pack;
static uint8_t ww_chord_on, ww_arp_on;  /* grown-up modes, independent */

/* vivid fixed colours (RGB565, no palette) for the showcase instruments */
#define WW_RGB(r, g, b) ((uint16_t)((((uint32_t)(r) & 0xF8u) << 8) | (((uint32_t)(g) & 0xFCu) << 3) | (((uint32_t)(b) & 0xF8u) >> 3)))
#define WW_WOOD      WW_RGB(168, 104, 48)
#define WW_WOOD_DK   WW_RGB(110, 62, 28)
#define WW_CREAM     WW_RGB(240, 214, 168)
#define WW_FRET      WW_RGB(60, 40, 30)
#define WW_STRING    WW_RGB(236, 238, 246)
#define WW_HOLE      WW_RGB(26, 18, 14)
#define WW_GOLD      WW_RGB(255, 200, 70)
#define WW_ORANGE    WW_RGB(255, 150, 50)
#define WW_STAGE     WW_RGB(28, 30, 64)
#define WW_METAL     WW_RGB(196, 206, 222)
#define WW_METAL_DK  WW_RGB(120, 132, 154)
#define WW_DOME      WW_RGB(40, 206, 226)
#define WW_DOME_LT   WW_RGB(170, 244, 252)
#define WW_DARK      WW_RGB(22, 22, 34)
#define WW_WHITE     WW_RGB(246, 246, 250)
#define WW_YELLOW    WW_RGB(255, 228, 92)
#define WW_RED       WW_RGB(255, 86, 86)
#define WW_GREEN     WW_RGB(96, 240, 128)
#define WW_CYAN      WW_RGB(96, 220, 255)
#define WW_BEAM      WW_RGB(46, 150, 190)
#define WW_NEBULA    WW_RGB(46, 24, 68)
#define WW_PURPLE    WW_RGB(198, 120, 255)
#define WW_PINK      WW_RGB(255, 120, 170)
#define WW_TRACK     WW_RGB(74, 82, 112)

#ifndef WILLWARE_NO_UI
static void ww_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t dy, s;
    for (dy = -r; dy <= r; dy++) {
        int32_t w = r * r - dy * dy;
        s = 0;
        while ((s + 1) * (s + 1) <= w && s < r)
            s++;
        cv_rect(cx - s, cy + dy, 2 * s, 1, c);
    }
}
#endif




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

/* grown-up modes on top of the pack lead: chords and/or an arpeggiator */
static void ww_lead_extras(track_t *l)
{
    if (ww_chord_on) {
        l->p[P_VOICE] = V_POLY;     /* a chord needs poly */
        l->p[P_CHRD] = 1;           /* DIA3, from the track's scale */
        l->p[P_VOIC] = 1;           /* OPEN */
    } else {
        l->p[P_CHRD] = 0;
        l->p[P_VOICE] = V_POLY;     /* no chord mode: every lead plays true chords */
    }
    if (ww_arp_on) {
        l->p[P_AMODE] = 3;          /* UPDN */
        l->p[P_ARATE] = l->p[P_SDIV];   /* one arp note per sequencer step */
        l->p[P_AOCT] = 1;
        l->p[P_AGATE] = 72;
        l->p[P_AHOLD] = 0;
        l->p[P_APROB] = 127;         /* always fire */
        l->p[P_ASWING] = 0;
        l->p[P_AORDER] = 0;
    } else {
        l->p[P_AMODE] = 0;
    }
}

/* the pack's character on top of a lead preset: voicing, sends, insertion.
 * The preset keeps its own oscillator/filter so voices stay distinct. */
static void ww_lead_voice(track_t *l)
{
    l->p[P_LEVEL] = 118;
    if (ww_pack == 0) {             /* TECHNO: wide poly lead (true chords) */
        l->p[P_LEVEL] = 112;
        l->p[P_VOICE] = V_POLY; l->p[P_DETUNE] = 10;
        l->p[P_CHOR] = 45; l->p[P_DLY] = 40; l->p[P_REV] = 26; l->p[P_GLIDE] = 6;
    } else if (ww_pack == 1) {      /* HOUSE: warm poly organ/lead */
        l->p[P_LEVEL] = 108;        /* level-matched to the other packs */
        l->p[P_VOICE] = V_POLY; l->p[P_DETUNE] = 8;
        l->p[P_CHOR] = 40; l->p[P_DLY] = 28; l->p[P_REV] = 34; l->p[P_GLIDE] = 2;
        l->p[P_ATK] = 34; l->p[P_DEC] = 55; l->p[P_SUS] = 110; l->p[P_REL] = 74;   /* ~220 ms tail */
        l->p[P_E4] = 70;            /* CUT: warm, no 1-4 kHz crowding */
        l->p[P_E6] = 10;            /* DRV: less toy-like */
        l->p[P_SGATE] = 100;        /* recorded phrases stay legato */
        l->p[P_LSYNC] = 5; l->p[P_LTRIG] = 1;   /* glue into the quarter-note pump */
        l->p[P_LPHASE] = 32; l->p[P_LD_AMP] = 26;
        l->p[P_ITYPE] = 0;
    } else if (ww_pack == 2) {      /* BOSSA: soft modeled nylon string */
        l->p[P_LEVEL] = 112;        /* level-matched to the other packs */
        l->p[P_VOICE] = V_POLY; l->p[P_DETUNE] = 0;
        l->p[P_CHOR] = 8; l->p[P_DLY] = 16; l->p[P_REV] = 38; l->p[P_GLIDE] = 0;
        l->p[P_E1] = 32;            /* STRC: near-ideal string, little inharmonic "marimba" */
        l->p[P_E2] = 42;            /* BRIT: warm nylon body */
        l->p[P_E3] = 112;           /* DAMP: a plucked decay, not an organ sustain */
        l->p[P_E4] = 0;             /* POS: clean burst, no comb-filtered nasal mid */
        l->p[P_E5] = 100;           /* ACC: finger pluck */
        l->p[P_E6] = 0;             /* no bow */
        l->p[P_E7] = 0;
        l->p[P_ATK] = 34; l->p[P_REL] = 88;   /* ~12 ms attack, natural ring */
        l->p[P_SGATE] = 84;
        l->p[P_ITYPE] = 0;
    } else {                        /* ROCK: electric guitar (distorted saw, no fuzz smear) */
        l->p[P_LEVEL] = 98;         /* level-matched to the other packs */
        l->p[P_VOICE] = V_POLY; l->p[P_DETUNE] = 8;
        l->p[P_CHOR] = 0; l->p[P_DLY] = 16; l->p[P_REV] = 14; l->p[P_GLIDE] = 0;
        l->p[P_E0] = 0;             /* saw */
        l->p[P_E4] = 104;           /* bright, cut through */
        l->p[P_E5] = 26;            /* a little bite */
        l->p[P_E6] = 104;           /* amp drive */
        l->p[P_DIST] = 45;          /* overdrive, but close intervals stay distinct */
        l->p[P_ITYPE] = 0;          /* no FUZZ insert: it smeared fast E/F and A/B pairs */
    }
    ww_lead_extras(l);
}

static void ww_chord_toggle(void) { ww_chord_on = (uint8_t)!ww_chord_on; ww_lead_voice(&trk[WW_LEAD_TRK]); }
static void ww_arp_toggle(void)   { ww_arp_on = (uint8_t)!ww_arp_on;     ww_lead_voice(&trk[WW_LEAD_TRK]); }

/* sane, deterministic common parameters for every pack track */
static void ww_common(track_t *t)
{
    t->p[P_LEVEL] = 100;
    t->p[P_PAN] = 0;
    t->p[P_MUTE] = 0;
    t->p[P_SLEN] = 16;
    t->p[P_SDIV] = 4;               /* N_DIV 4 = 8T, not 1/16 */
    t->p[P_SSWING] = 0;
    t->p[P_SGATE] = 64;
    t->p[P_VOICE] = V_POLY;
    t->p[P_GLIDE] = 0;
    t->p[P_DIST] = 0;
    t->p[P_ITYPE] = 0;              /* no insert */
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

/* groove helpers: stack drum lanes on a step, set velocity, accent a lane or a
 * note (127), and slide a bass note into the next one */
static void ww_addhit(track_t *t, uint32_t s, uint32_t mask)
{
    t->step[s].time = ST_NOTE;
    t->step[s].hit |= (uint8_t)mask;
    if (!t->step[s].vel)
        t->step[s].vel = 110;
}
static void ww_vel(track_t *t, uint32_t s, uint32_t v) { t->step[s].vel = (uint8_t)v; }
static void ww_acc(track_t *t, uint32_t s, uint32_t mask) { t->step[s].acc |= (uint8_t)mask; }
static void ww_nacc(track_t *t, uint32_t s) { t->step[s].flags |= SF_ACCENT; }
static void ww_slide(track_t *t, uint32_t s) { t->step[s].flags |= SF_SLIDE; }

static void ww_apply_pack(uint8_t pack)
{
    track_t *d, *b, *c, *l;
    uint32_t i;
    ww_pack = (uint8_t)(pack % WW_NPACK);

    for (i = 0; i < NTRK; i++) {
        ww_clear_steps(&trk[i]);
        ww_common(&trk[i]);
    }

    /* T1 drums (lanes: 0 KICK 1 SNARE 2 CLAP 3 HAT 4 OPENHAT 5 TOM 6 RIM 7 BELL) */
    d = &trk[0];
    ww_sound(d, ENGI_DRUM, 0);
    d->p[P_LEVEL] = 100;
    b = &trk[1];
    c = &trk[2];
    if (ww_pack == 0) {             /* TECHNO: four-floor, acid 303, rave stabs */
        d->p[P_LN0] = 127; d->p[P_LN1] = 90;  d->p[P_LN2] = 100;
        d->p[P_LN3] = 52;  d->p[P_LN4] = 82;  d->p[P_LN5] = 74;
        d->p[P_LN6] = 78;  d->p[P_LN7] = 90;
        for (i = 0; i < 16u; i++)
            ww_addhit(d, i, 0x8);                      /* rolling closed 16ths */
        for (i = 0; i < 16u; i += 4)
            ww_addhit(d, i, 0x1);                      /* four on the floor */
        for (i = 2; i < 16u; i += 4) {
            ww_addhit(d, i, 0x10);                     /* open hat offbeats */
            ww_acc(d, i, 0x18);
        }
        ww_addhit(d, 4, 0x4); ww_addhit(d, 12, 0x4);   /* clap 2 & 4 */
        ww_addhit(d, 7, 0x40); ww_addhit(d, 15, 0x40); /* rim pickups */
        ww_acc(d, 4, 0x1); ww_acc(d, 12, 0x1);         /* kick lift */
        ww_sound(b, 0, 4 /* ACID */);                  /* 303 line */
        b->p[P_LEVEL] = 92; b->p[P_E4] = 58; b->p[P_E5] = 108;
        b->p[P_E6] = 44; b->p[P_SGATE] = 50; b->p[P_GLIDE] = 12; b->p[P_DIST] = 30;
        {
            static const uint8_t AC[16] = {45,45,57,45, 48,45,52,45,
                                           45,45,57,45, 48,43,52,45};
            for (i = 0; i < 16u; i++) {
                ww_note1(b, i, AC[i]);
                ww_vel(b, i, (i % 4u) == 0u ? 116u : 92u);
                if (i == 2u || i == 7u || i == 15u)
                    ww_slide(b, i);
            }
        }
        ww_sound(c, 0, 3 /* PWM STR */);               /* Am7 rave stab */
        c->p[P_LEVEL] = 62; c->p[P_SGATE] = 28; c->p[P_E4] = 82; c->p[P_E6] = 26;
        ww_chord(c, 4, 60, 64, 67);  ww_chord(c, 12, 60, 64, 67);
        ww_chord(c, 14, 57, 60, 64);
        ww_nacc(c, 4); ww_nacc(c, 12);
    } else if (ww_pack == 1) {      /* HOUSE: four-floor, offbeat organ stabs, pumping bass */
        ww_sound(d, ENGI_DRUM, 2 /* TIGHT KIT */);
        d->p[P_LEVEL] = 109;
        d->p[P_LN0] = 127; d->p[P_LN1] = 0;   d->p[P_LN2] = 84;
        d->p[P_LN3] = 46;  d->p[P_LN4] = 82;  d->p[P_LN5] = 0;
        d->p[P_LN6] = 40;  d->p[P_LN7] = 0;
        d->p[P_E1] = 48;    /* TUNE: kick weight around 60 Hz */
        d->p[P_E2] = 62;    /* TONE */
        d->p[P_E3] = 50;    /* DECY: tight kick and clap */
        d->p[P_E4] = 80;    /* SNAP: click */
        d->p[P_E5] = 104;
        d->p[P_E7] = 12;    /* DRV: presence */
        d->p[P_SLEN] = 64;
        d->p[P_SSWING] = 30;                           /* ~56 % 16th swing */
        for (i = 0; i < 64u; i++) {
            uint32_t p = i % 16u;
            if (p % 4u == 0u)                          /* four on the floor */
                ww_addhit(d, i, 0x1);
            ww_addhit(d, i, 0x8);                      /* 16th shaker */
            if (p == 2u || p == 6u || p == 10u || p == 14u) {
                ww_addhit(d, i, 0x10);                 /* open hat offbeats */
                ww_acc(d, i, 0x18);
            }
            if (p == 4u || p == 12u) {                 /* clap 2 & 4 */
                ww_addhit(d, i, 0x4);
                ww_acc(d, i, 0x4);
            }
            if (p == 7u || p == 15u)                   /* rim pickups */
                ww_addhit(d, i, 0x40);
            ww_vel(d, i, p % 4u == 0u ? 96u : (p == 2u || p == 6u || p == 10u || p == 14u) ? 76u :
                       (p == 4u || p == 12u) ? 88u : 30u);
        }

        ww_sound(b, 0, 2 /* SQR BASS */);
        b->p[P_LEVEL] = 109;
        b->p[P_E4] = 50;    /* CUT */
        b->p[P_E5] = 24;    /* RES */
        b->p[P_E6] = 18;    /* DRV */
        b->p[P_ED_FLT] = 18;/* filter pluck on every note */
        b->p[P_ATK] = 2;  b->p[P_DEC] = 48;
        b->p[P_SUS] = 42; b->p[P_REL] = 48;
        b->p[P_SGATE] = 34; b->p[P_SSWING] = 30;
        b->p[P_LSYNC] = 5; b->p[P_LTRIG] = 1;   /* 1/4 LFO, free: the kick pump */
        b->p[P_LPHASE] = 32; b->p[P_LD_AMP] = 34;
        b->p[P_SLEN] = 64;
        {
            static const uint8_t ROOT[4] = {45,41,38,43};    /* A F D G */
            static const uint8_t FIFTH[4] = {52,48,45,50};
            for (i = 0; i < 64u; i++) {
                uint32_t blk = i / 16u, p = i % 16u;
                if (p == 0u || p == 4u || p == 8u || p == 12u) {
                    ww_note1(b, i, ROOT[blk]);
                    ww_vel(b, i, p == 0u ? 112u : 100u);
                } else if (p == 2u || p == 10u) {
                    ww_note1(b, i, (uint8_t)(ROOT[blk] + 12u));
                    ww_vel(b, i, 84u);                       /* octave bounce */
                } else if (p == 6u || p == 14u) {
                    ww_note1(b, i, FIFTH[blk]);
                    ww_vel(b, i, 92u);
                }
                if (p == 14u)
                    ww_slide(b, i);                          /* into the next bar */
            }
        }

        ww_sound(c, 0, 3 /* PWM STR */);
        c->p[P_LEVEL] = 89;  /* warm stabs, level-matched */
        c->p[P_SGATE] = 40;  c->p[P_SSWING] = 30;
        c->p[P_E4] = 72;     /* CUT: warm */
        c->p[P_E6] = 16;     /* DRV */
        c->p[P_CHOR] = 18;   c->p[P_DLY] = 20; c->p[P_REV] = 22;
        c->p[P_LSYNC] = 5; c->p[P_LTRIG] = 1;   /* pump with the kick */
        c->p[P_LPHASE] = 32; c->p[P_LD_AMP] = 30;
        c->p[P_SLEN] = 64;
        {
            /* rootless 9th / 13th voicings: Am9 | Fmaj9 | Dm9 | G13 */
            static const uint8_t CH[4][4] = {
                {60,64,67,71},   /* C E G B */
                {57,60,64,67},   /* A C E G */
                {53,57,60,64},   /* F A C E */
                {59,62,65,69},   /* B D F A */
            };
            for (i = 0; i < 64u; i++) {
                uint32_t p = i % 16u;
                if (p == 2u || p == 6u || p == 10u || p == 14u) {
                    ww_note(c, i, CH[i / 16u], 4);
                    ww_vel(c, i, (p == 2u || p == 10u) ? 104u : 88u);
                }
            }
            ww_nacc(c, 2); ww_nacc(c, 10);
        }
    } else if (ww_pack == 2) {      /* BOSSA: brushes, 3-2 clave, nylon comping, upright bass */
        ww_sound(d, ENGI_DRUM, 1 /* DEEP KIT: acoustic weight */);
        d->p[P_LEVEL] = 122;
        d->p[P_LN0] = 76;  d->p[P_LN1] = 44;  d->p[P_LN2] = 0;
        d->p[P_LN3] = 26;  d->p[P_LN4] = 0;   d->p[P_LN5] = 0;
        d->p[P_LN6] = 52;  d->p[P_LN7] = 0;            /* rim/clave, no cymbal */
        d->p[P_E1] = 68;    /* TUNE: less sub in the kick */
        d->p[P_E2] = 56;    /* TONE: darker, wooden */
        d->p[P_E3] = 46;    /* DECY: shorter kick, no boom */
        d->p[P_E4] = 44;    /* SNAP: brushes, not sticks */
        d->p[P_E5] = 88;
        d->p[P_REV] = 22;
        d->p[P_SLEN] = 64;                             /* four bars, not one */
        for (i = 0; i < 64u; i++) {
            uint32_t p = i % 16u;
            if (p == 0u || p == 8u)                    /* soft surdo 1 & 3 */
                ww_addhit(d, i, 0x1);
            if (p == 14u)                              /* pickup into the next bar */
                ww_addhit(d, i, 0x1);
            if ((p & 1u) == 0u) {                      /* brush sweep on the 8ths */
                ww_addhit(d, i, 0x2);
                ww_addhit(d, i, 0x8);
            }
            if (p == 4u || p == 12u)                   /* accents under the sweep */
                ww_acc(d, i, 0x2);
            if (p == 0u || p == 3u || p == 6u || p == 10u || p == 12u) {
                ww_addhit(d, i, 0x40);                 /* 3-2 son clave */
                ww_acc(d, i, 0x40);
            }
            ww_vel(d, i, (p == 0u || p == 8u) ? 78u : (p == 14u) ? 58u :
                       (p == 4u || p == 12u) ? 40u : 28u);
        }

        ww_sound(b, 0, 5 /* SINE KEY */);              /* round upright bass */
        b->p[P_LEVEL] = 118;
        b->p[P_E0] = 2;     /* TRI: wood, not a sub */
        b->p[P_E1] = 0;
        b->p[P_E2] = 40;
        b->p[P_E3] = 8;     /* NOIS: a little finger */
        b->p[P_E4] = 46;    /* CUT: dark body */
        b->p[P_E5] = 18;
        b->p[P_E6] = 4;
        b->p[P_E7] = 64;
        b->p[P_ATK] = 3;    b->p[P_DEC] = 58;
        b->p[P_SUS] = 60;   b->p[P_REL] = 64;
        b->p[P_SGATE] = 82; b->p[P_REV] = 14;
        b->p[P_SQNT] = 0;   /* the nudges below play */
        b->p[P_SLEN] = 64;
        {
            static const uint8_t ROOT[8] = {45,50,50,43,48,41,47,40};   /* A D D G C F B E */
            static const uint8_t FIFTH[8] = {52,57,57,50,55,48,54,47};
            for (i = 0; i < 64u; i++) {
                uint32_t blk = i / 8u, pos = i % 8u;
                if (pos == 0u) {
                    ww_note1(b, i, ROOT[blk]);
                    ww_vel(b, i, blk == 0u ? 100u : 92u);
                    step_set_nudge(&b->step[i], 1);    /* sit behind the beat */
                } else if (pos == 4u) {
                    ww_note1(b, i, FIFTH[blk]);
                    ww_vel(b, i, 74u);
                } else if (pos == 6u) {
                    ww_note1(b, i, (uint8_t)(ROOT[blk] + 12u));
                    ww_vel(b, i, 62u);                 /* octave lift */
                }
            }
        }

        ww_sound(c, ENGI_PHYS, 2 /* PLUCK: modeled nylon */);
        c->p[P_LEVEL] = 98;
        c->p[P_E1] = 46;    /* STRC: nylon, not steel */
        c->p[P_E2] = 50;    /* BRIT: warm */
        c->p[P_E3] = 96;    /* DAMP */
        c->p[P_E4] = 44;    /* POS */
        c->p[P_E5] = 100;   /* ACC: finger attack */
        c->p[P_REL] = 88;
        c->p[P_SGATE] = 84;                            /* let the 7ths ring */
        c->p[P_CHOR] = 0;   c->p[P_DLY] = 10; c->p[P_REV] = 28;
        c->p[P_SQNT] = 0;
        c->p[P_SLEN] = 64;
        {
            /* rootless bossa voicings: 3rd / 7th / 9th, moving in fifths */
            static const uint8_t CH[8][3] = {
                {64,67,71},   /* Am7  (E G B)  */
                {60,66,69},   /* D7   (C F# A) */
                {60,65,69},   /* Dm7  (C F A)  */
                {59,62,65},   /* G7   (B D F)  */
                {59,64,67},   /* Cmaj7(B E G)  */
                {60,64,69},   /* Fmaj7(C E A)  */
                {62,65,69},   /* Bm7b5(D F A)  */
                {59,62,68},   /* E7   (B D G#) */
            };
            static const uint8_t STAB[5] = {0,3,6,10,12};   /* 3-2 clave comping */
            static const uint8_t SV[5] = {104,60,92,76,56};
            static const int8_t SN[5] = {2,1,2,1,2};        /* human: ~10-20 ms behind */
            for (i = 0; i < 64u; i++) {
                uint32_t p = i % 16u, k;
                for (k = 0; k < 5u; k++)
                    if (STAB[k] == p) {
                        uint32_t blk = i / 8u;
                        ww_chord(c, i, CH[blk][0], CH[blk][1], CH[blk][2]);
                        ww_vel(c, i, SV[k]);
                        step_set_nudge(&c->step[i], SN[k]);
                    }
            }
            ww_nacc(c, 0);
        }
    } else {                        /* ROCK: deep kit, backbeat, power chords, round bass */
        ww_sound(d, ENGI_DRUM, 1 /* DEEP KIT */);      /* acoustic weight, real drums */
        d->p[P_LEVEL] = 91;
        d->p[P_LN0] = 127; d->p[P_LN1] = 118; d->p[P_LN2] = 0;
        d->p[P_LN3] = 46;  d->p[P_LN4] = 86;  d->p[P_LN5] = 104;
        d->p[P_LN6] = 0;   d->p[P_LN7] = 0;            /* no bell / cowbell */
        ww_addhit(d, 0, 0x1);  ww_addhit(d, 6, 0x1);   /* kick: 1, & of 2 */
        ww_addhit(d, 8, 0x1);  ww_addhit(d, 11, 0x1);  /* 3, & of 4 (push) */
        ww_acc(d, 0, 0x1);     ww_acc(d, 8, 0x1);
        ww_addhit(d, 4, 0x2);  ww_addhit(d, 12, 0x2);  /* backbeat 2 & 4 */
        ww_acc(d, 4, 0x2);     ww_acc(d, 12, 0x2);
        for (i = 0; i < 16u; i += 2)
            ww_addhit(d, i, 0x8);                      /* eighth hats */
        ww_acc(d, 2, 0x8);  ww_acc(d, 6, 0x8);
        ww_acc(d, 10, 0x8); ww_acc(d, 14, 0x8);        /* accented hats */
        ww_addhit(d, 0, 0x10);                         /* open-hat crash wash */
        ww_acc(d, 0, 0x10);
        ww_addhit(d, 14, 0x10);                        /* open hat lift */
        ww_addhit(d, 13, 0x20);                        /* tom fill */
        ww_addhit(d, 15, 0x22);                        /* snare+tom fill */
        ww_sound(b, 0, 7 /* SUB BASS */);              /* round, deep electric bass */
        b->p[P_LEVEL] = 91; b->p[P_E4] = 58; b->p[P_E5] = 16; b->p[P_E6] = 24;
        b->p[P_DIST] = 20; b->p[P_SGATE] = 52;
        {
            static const uint8_t RB[8] = {45,45,43,43,50,50,45,45}; /* A A G G D D A A */
            for (i = 0; i < 8u; i++) {
                ww_note1(b, i * 2u, RB[i]);
                ww_vel(b, i * 2u, (i & 1u) ? 92u : 116u);
            }
        }
        ww_nacc(b, 0); ww_nacc(b, 8);                  /* accented roots */
        ww_sound(c, 0, 3 /* PWM STR */);               /* A5 G5 D5 A5 */
        c->p[P_LEVEL] = 80; c->p[P_SGATE] = 26; c->p[P_E6] = 92; c->p[P_DIST] = 55;
        c->p[P_E4] = 86;
        ww_chord(c, 0, 45, 52, 57);  ww_chord(c, 2, 45, 52, 57);
        ww_chord(c, 4, 43, 50, 55);  ww_chord(c, 6, 43, 50, 55);
        ww_chord(c, 8, 50, 57, 62);  ww_chord(c, 10, 50, 57, 62);
        ww_chord(c, 12, 45, 52, 57); ww_chord(c, 14, 45, 52, 57);
        ww_chord(c, 15, 45, 52, 57);                   /* push into loop */
        ww_nacc(c, 0); ww_nacc(c, 8);
    }

    /* T4 lead: live, scale-locked, voice from the pack's own genre list */
    l = &trk[3];
    {
        const ww_packdef_t *pd = &ww_packs[ww_pack];
        ww_sound(l, pd->leng, pd->leads[pd->def % pd->nleads]);
    }
    ww_lead_voice(l);
    l->p[P_ROOT] = 9;               /* A */
    l->p[P_SCALE] = 6;              /* MPEN */
    l->p[P_QUANT] = QN_SNAP;        /* every key rounds into the scale */
    l->p[P_TRANS] = 0;

    song.g[G_BPM] = ww_packs[ww_pack].bpm;
    song.g[G_SWING] = 0;
    song.g[G_CLOCK] = 0;
    song.sel = WW_LEAD_TRK;
}

/* boot hook: fm1_main calls this after autosave_boot */
static void ww_boot(void)
{
    ww_apply_pack(0);
}

#ifndef WILLWARE_NO_UI
/* ---------------------------------------------------------------- kid UI ---
 * A full-screen picture screen replaces the normal page while ww_mode is on.
 * No reading required: two big tiles (pack, lead), a transport shape, and four
 * coloured macro bars. The keys always play the lead; K1-K4 are safe macros. */

static uint8_t ww_mode = 1;

/* per-lead macros, Model:Cycles style: the four knobs mean different things
 * for each lead voice. Indexed by ANALOG preset (the lead is always ANALOG). */
typedef struct { const char *name; uint16_t param; int16_t lo, hi; } ww_macro_t;
#define WW_MAC(nm, pm, lo_, hi_) { nm, pm, lo_, hi_ }
static const ww_macro_t ww_macros[12][4] = {
    { WW_MAC("ZING", P_E4, 40, 120),  WW_MAC("FIZZ", P_E6, 0, 90),
      WW_MAC("ECHO", P_DLY, 0, 90),  WW_MAC("SPACE", P_REV, 0, 85) },    /* 0 SAW LEAD */
    { WW_MAC("GLOW", P_E4, 30, 110),  WW_MAC("SWELL", P_ATK, 0, 127),
      WW_MAC("HALO", P_CHOR, 0, 90), WW_MAC("SPACE", P_REV, 0, 85) },    /* 1 SOFT PAD */
    { WW_MAC("THUMP", P_E4, 20, 110), WW_MAC("BITE", P_E5, 0, 100),
      WW_MAC("DIRT", P_E6, 0, 100),  WW_MAC("ECHO", P_DLY, 0, 80) },     /* 2 SQR BASS */
    { WW_MAC("GLOW", P_E4, 30, 120),  WW_MAC("WIDTH", P_E1, 0, 127),
      WW_MAC("HALO", P_CHOR, 0, 90), WW_MAC("SPACE", P_REV, 0, 85) },    /* 3 PWM STR */
    { WW_MAC("SQUELCH", P_E4, 20, 120), WW_MAC("BITE", P_E5, 0, 120),
      WW_MAC("DIRT", P_E6, 0, 100),  WW_MAC("ECHO", P_DLY, 0, 90) },     /* 4 ACID */
    { WW_MAC("GLOW", P_E4, 30, 120),  WW_MAC("PLINK", P_DEC, 0, 127),
      WW_MAC("HALO", P_CHOR, 0, 90), WW_MAC("SPACE", P_REV, 0, 85) },    /* 5 SINE KEY */
    { WW_MAC("SWEEP", P_E4, 40, 120), WW_MAC("BITE", P_E5, 0, 120),
      WW_MAC("HALO", P_CHOR, 0, 90), WW_MAC("ECHO", P_DLY, 0, 90) },     /* 6 RAVE */
    { WW_MAC("THUMP", P_E4, 20, 110), WW_MAC("DIRT", P_E6, 0, 100),
      WW_MAC("ECHO", P_DLY, 0, 80),  WW_MAC("SPACE", P_REV, 0, 85) },    /* 7 SUB BASS */
    { WW_MAC("TWANG", P_E4, 30, 120), WW_MAC("RING", P_DEC, 0, 127),
      WW_MAC("ECHO", P_DLY, 0, 90),  WW_MAC("SPACE", P_REV, 0, 85) },    /* 8 PLUCK */
    { WW_MAC("BLAZE", P_E4, 30, 120), WW_MAC("BITE", P_E5, 0, 110),
      WW_MAC("ECHO", P_DLY, 0, 90),  WW_MAC("SPACE", P_REV, 0, 85) },    /* 9 BRASS */
    { WW_MAC("BREEZE", P_E4, 30, 120), WW_MAC("RUSH", P_E3, 0, 120),
      WW_MAC("ECHO", P_DLY, 0, 90),  WW_MAC("SPACE", P_REV, 0, 85) },    /* 10 WIND */
    { WW_MAC("GLOW", P_E4, 30, 120),  WW_MAC("SWELL", P_ATK, 0, 127),
      WW_MAC("HALO", P_CHOR, 0, 90), WW_MAC("SPACE", P_REV, 0, 85) },    /* 11 STRINGS */
};

static const ww_macro_t *ww_lead_macros(void)
{
    int32_t eng = trk[WW_LEAD_TRK].eng_req % NENGINES;
    int32_t pi = trk[WW_LEAD_TRK].preset;
    if (eng == ENGI_PHYS)
        return ww_macros[8];            /* guitar feel: TWANG / RING / ECHO / SPACE */
    if (pi < 0 || pi >= 12)
        pi = 0;
    return ww_macros[pi];
}

/* each lead has a body: 0 round, 1 tall, 2 wide, 3 spiky */
static uint8_t ww_shape(void)
{
    int32_t pi = trk[WW_LEAD_TRK].preset;
    switch (pi) {
    case 2: case 7: case 10:
        return 1;                        /* basses, wind: tall */
    case 9:
        return 2;                        /* brass: wide */
    case 0: case 4: case 6: case 8:
        return 3;                        /* lead/acid/rave/pluck: spiky */
    default:
        return 0;                        /* pads, keys, strings: round */
    }
}

/* full-screen takeover animation while a knob is turned */
enum { WW_AN_SUN, WW_AN_WOBBLE, WW_AN_ECHO, WW_AN_ROCKET };
static uint8_t ww_anim_on, ww_anim_kind;
static uint32_t ww_anim_t0, ww_anim_last;
static int16_t ww_anim_val;
static uint8_t ww_anim_knob;            /* which macro started the burst: its colour */
static uint8_t ww_anim_amt = 128;       /* 0..255: where the knob landed, scales the effect */
static int8_t ww_anim_dir = 1;          /* last turn direction */
static uint8_t ww_react_face;           /* 0..255: how hard the character reacts */
static int16_t ww_react_sq;             /* squash/stretch, -10..+11 px */
static uint8_t ww_last_k = 0xFF;
static uint8_t ww_wob_k = 0xFF;
static uint32_t ww_wob_t0, ww_wob_last;
static uint8_t ww_aud_state;            /* 0 idle, 1 preview pending, 2 preview sounding */
static uint32_t ww_aud_t0;
#define WW_ANIM_MS 800u
#define WW_REACT_MS 650u

static uint8_t ww_anim_for(uint16_t param)
{
    if (param == P_REV)
        return WW_AN_ROCKET;
    if (param == P_DLY || param == P_CHOR)
        return WW_AN_ECHO;
    if (param == P_E5 || param == P_E6 || param == P_E1 || param == P_E3)
        return WW_AN_WOBBLE;
    return WW_AN_SUN;
}

static int ww_ui_on(void) { return ww_mode; }

static void ww_ui_macro(uint32_t k, int32_t s)
{
    const ww_macro_t *m = &ww_lead_macros()[k];
    int16_t *vp = &trk[WW_LEAD_TRK].p[m->param];
    int32_t v = *vp + s * 4;
    uint32_t now = fm1_ms;
    uint8_t kind = ww_anim_for(m->param);
    if (v < m->lo)
        v = m->lo;
    if (v > m->hi)
        v = m->hi;
    *vp = (int16_t)v;
    {
        int32_t span = (int32_t)m->hi - (int32_t)m->lo;
        ww_anim_amt = span > 0 ? (uint8_t)((v - m->lo) * 255 / span) : 128;
        ww_anim_dir = s >= 0 ? 1 : -1;
    }
    ww_last_k = (uint8_t)k;             /* the knob strip redraws itself */
    if ((uint8_t)k != ww_wob_k) {       /* a new knob: start its pop/wobble */
        ww_wob_k = (uint8_t)k;
        ww_wob_t0 = now;
    }
    ww_wob_last = now;                  /* keep the wobble alive while turning */
    if (kind != ww_anim_kind || ww_anim_last == 0u || now - ww_anim_last > 300u ||
        now - ww_anim_t0 > 360u) {
        ww_anim_kind = kind;            /* a new burst: play the reaction once */
        ww_anim_knob = (uint8_t)k;
        ww_anim_t0 = now;
        ww_anim_on = 1;
    }
    ww_anim_last = now;
    ww_anim_val = (int16_t)v;
}

/* PRESETS knob: cycle the lead voice within the current pack's genre list */
static void ww_ui_lead_step(int32_t s)
{
    track_t *t = &trk[WW_LEAD_TRK];
    const ww_packdef_t *pd = &ww_packs[ww_pack];
    int32_t i, cur = 0, n = s > 0 ? s : -s, d = s > 0 ? 1 : -1;
    for (i = 0; i < (int32_t)pd->nleads; i++)
        if (pd->leads[i] == t->preset) {
            cur = i;
            break;
        }
    for (; n > 0; n--)
        cur = (cur + d + (int32_t)pd->nleads) % (int32_t)pd->nleads;
    t->eng_req = t->engine = pd->leng;     /* the pack's lead lives in its engine */
    apply_preset_to(t, pd->leads[cur]);
    ww_lead_voice(t);                      /* keep the pack's character */
    ww_aud_state = 1u;                     /* hear the new voice (ww_ui_draw) */
    ww_aud_t0 = fm1_ms;
}

/* ALGORITHM knob: cycle packs */
static void ww_ui_pack_step(int32_t s)
{
    int32_t n = s > 0 ? s : -s, d = s > 0 ? 1 : -1;
    for (; n > 0; n--) {
        int32_t p = (int32_t)ww_pack + d;
        if (p < 0)
            p = WW_NPACK - 1;
        if (p >= WW_NPACK)
            p = 0;
        ww_apply_pack((uint8_t)p);
    }
    ww_aud_state = 1u;                     /* hear the pack's lead voice */
    ww_aud_t0 = fm1_ms;
}

/* the animated buddy: bobs and mouths on the beat, blinks, sleeps when stopped.
 * Drawn into its own region only, so the static chrome is never repainted. */
static void ww_draw_char(int32_t bob, int32_t sway, int32_t arm, int32_t mouth, int32_t eyeh,
                         int32_t dot, uint8_t playing, uint8_t keys)
{
    int32_t i, bx, by, bw, bh, r, ex, ey, cy;
    int32_t sq = ww_react_sq, face = ww_react_face;
    uint8_t sh = ww_shape();
    cv_begin(160, 100, T_BG);

    /* four beat dots (light up in sequence while playing) */
    for (i = 0; i < 4; i++)
        cv_rect(50 + i * 16, 94, 8, 5, (playing && i == dot) ? T_ACCENT : T_DIM);

    switch (sh) {
    case 1: bx = 46; by = 2;  bw = 68;  bh = 84; r = 24; break;   /* tall */
    case 2: bx = 20; by = 22; bw = 120; bh = 54; r = 24; break;   /* wide */
    case 3: bx = 34; by = 10; bw = 92;  bh = 70; r = 22; break;   /* spiky */
    default: bx = 30; by = 8; bw = 100; bh = 74; r = 26; break;   /* round */
    }
    bx += sway;
    by += bob;
    bx += sq / 2;                        /* squash / stretch around the centre */
    by -= sq / 2;
    bw -= sq;
    bh += sq;
    arm -= face * 6 / 255;               /* arms lift a little on a hit */

    /* arms, out to the body's sides, raising on the beat */
    cv_rect(bx - 14, by + 34 + arm, 12, 16, T_THEME);
    cv_rect(bx + bw + 2, by + 34 + arm, 12, 16, T_THEME);

    cv_rrect(bx, by, bw, bh, r, T_THEME, T_BG);

    /* head decoration per shape */
    if (sh == 1)                                  /* tall: halo */
        cv_rect(bx + bw / 2 - 11, by - 6, 22, 3, T_ACCENT);
    else if (sh == 2) {                           /* wide: ears */
        cv_rect(bx - 8, by + 16, 8, 16, T_THEME);
        cv_rect(bx + bw, by + 16, 8, 16, T_THEME);
    } else {                                      /* round/spiky: antenna (+ horns) */
        cv_rect(bx + bw / 2 - 2, by - 7, 4, 9, T_ACCENT);
        if (sh == 3) {
            cv_rect(bx + 4, by - 2, 8, 8, T_ACCENT);
            cv_rect(bx + bw - 12, by - 2, 8, 8, T_ACCENT);
        }
    }

    /* eyes and mouth, placed by the body's centre; the face reacts to a knob turn */
    ex = bx + bw / 2;
    ey = by + bh / 3;
    cy = by + bh * 2 / 3;
    {
        int32_t ew = 10 + face * 6 / 255;
        int32_t eh = eyeh + face * 4 / 255;
        int32_t mw = 20 + face * 4 / 255;
        int32_t mh = mouth + face * 10 / 255;
        cv_rect(ex - 15 - ew / 2, ey, ew, eh, T_INK);
        cv_rect(ex + 15 - ew / 2, ey, ew, eh, T_INK);
        cv_rect(ex - mw / 2, cy, mw, mh, T_INK);
    }

    /* little sparkles while a key is held */
    if (keys) {
        cv_rect(bx - 2, by - 16, 4, 4, T_ACCENT);
        cv_rect(bx + bw - 2, by - 12, 4, 4, T_ACCENT);
        cv_rect(bx - 4, by + bh + 2, 4, 4, T_ACCENT);
        cv_rect(bx + bw + 2, by + bh - 2, 4, 4, T_ACCENT);
    }
    cv_blit(40, 34);
}

/* static chrome: title, transport shape, pack/lead chips, macro bars */
/* a little icon on a knob's face, chosen by what the knob controls */
enum { WI_SUN, WI_SPARK, WI_RINGS, WI_ROCKET, WI_NOTE, WI_FALL,
       WI_SWIRL, WI_STAR, WI_WAVE, WI_FLAME, WI_BOLT, WI_TIRE };

/* each pack gives its four knobs their own faces */
static const uint8_t ww_pack_icons[][4] = {
    { WI_SUN,   WI_SPARK, WI_RINGS, WI_ROCKET },   /* TECHNO */
    { WI_NOTE,  WI_FALL,  WI_SWIRL, WI_STAR },     /* HOUSE */
    { WI_WAVE,  WI_FALL,  WI_RINGS, WI_SUN },      /* SAMBA */
    { WI_FLAME, WI_BOLT,  WI_TIRE,  WI_STAR },     /* ROCK */
};

static void ww_icon(int32_t cx, int32_t cy, uint8_t id, uint16_t col)
{
    uint16_t d = WW_DARK;
    switch (id) {
    case WI_SPARK:                            /* grit: a sparkle */
        cv_rect(cx - 1, cy - 6, 2, 12, d);
        cv_rect(cx - 6, cy - 1, 12, 2, d);
        break;
    case WI_RINGS:                            /* echo: rings */
        ww_disc(cx, cy, 7, d);
        ww_disc(cx, cy, 5, col);
        ww_disc(cx, cy, 2, d);
        break;
    case WI_ROCKET:                           /* space: a rocket */
        cv_rect(cx - 3, cy - 4, 6, 9, d);
        cv_rect(cx - 1, cy - 8, 2, 4, d);
        cv_rect(cx - 5, cy + 3, 2, 3, d);
        cv_rect(cx + 3, cy + 3, 2, 3, d);
        break;
    case WI_NOTE:                             /* keys: a note */
        ww_disc(cx - 2, cy + 4, 3, d);
        cv_rect(cx + 1, cy - 6, 2, 11, d);
        cv_rect(cx + 3, cy - 6, 3, 2, d);
        break;
    case WI_FALL:                             /* plink: falling bars */
        cv_rect(cx - 6, cy - 6, 3, 12, d);
        cv_rect(cx - 2, cy - 2, 3, 8, d);
        cv_rect(cx + 2, cy + 2, 3, 4, d);
        break;
    case WI_SWIRL:                            /* chorus: two linked circles */
        ww_disc(cx - 3, cy, 4, d);
        ww_disc(cx + 3, cy, 4, d);
        ww_disc(cx - 3, cy, 2, col);
        ww_disc(cx + 3, cy, 2, col);
        break;
    case WI_STAR:                             /* space: a star */
        cv_rect(cx - 1, cy - 7, 2, 14, d);
        cv_rect(cx - 7, cy - 1, 14, 2, d);
        ww_disc(cx - 4, cy - 4, 2, d);
        ww_disc(cx + 4, cy - 4, 2, d);
        ww_disc(cx - 4, cy + 4, 2, d);
        ww_disc(cx + 4, cy + 4, 2, d);
        break;
    case WI_WAVE:                             /* beach: a wave */
        ww_disc(cx - 5, cy + 2, 2, d);
        ww_disc(cx, cy - 2, 2, d);
        ww_disc(cx + 5, cy + 2, 2, d);
        break;
    case WI_FLAME:                            /* rock: a flame */
        cv_rect(cx - 3, cy + 1, 7, 5, d);
        ww_disc(cx, cy - 2, 4, d);
        cv_rect(cx - 1, cy - 7, 2, 3, d);
        ww_disc(cx, cy + 2, 2, col);
        break;
    case WI_BOLT:                             /* rock: lightning */
        cv_rect(cx, cy - 7, 5, 3, d);
        cv_rect(cx - 2, cy - 4, 5, 3, d);
        cv_rect(cx - 4, cy - 1, 5, 3, d);
        cv_rect(cx - 6, cy + 2, 5, 3, d);
        break;
    case WI_TIRE:                             /* rock: a wheel */
        ww_disc(cx, cy, 7, d);
        ww_disc(cx, cy, 4, col);
        ww_disc(cx, cy, 2, d);
        break;
    default:                                  /* brightness: a sun */
        ww_disc(cx, cy, 4, d);
        cv_rect(cx - 1, cy - 8, 2, 2, d);
        cv_rect(cx - 1, cy + 6, 2, 2, d);
        cv_rect(cx - 8, cy - 1, 2, 2, d);
        cv_rect(cx + 6, cy - 1, 2, 2, d);
        break;
    }
}

/* the four knob faces; tilt wobbles the pointer of the knob just turned */
/* a unit-circle table (22.5° steps, 256 = 1) for the knob gauges */
static const int16_t WW_C16[16] = { 256, 237, 181, 98, 0, -98, -181, -237,
                                    -256, -237, -181, -98, 0, 98, 181, 237 };
static const int16_t WW_S16[16] = { 0, 98, 181, 237, 256, 237, 181, 98,
                                    0, -98, -181, -237, -256, -237, -181, -98 };

/* the four macro knobs' colours: the reaction inherits the one just turned */
static const uint16_t WW_KCOL[4] = { WW_ORANGE, WW_GREEN, WW_CYAN, WW_PURPLE };

/* blend RGB565 a -> b, t 0..256 */
static uint16_t ww_mix565(uint16_t a, uint16_t b, uint32_t t)
{
    uint32_t r = (((a >> 11) * (256u - t) + (b >> 11) * t) >> 8) & 31u;
    uint32_t g = ((((a >> 5) & 63u) * (256u - t) + ((b >> 5) & 63u) * t) >> 8) & 63u;
    uint32_t bl = (((a & 31u) * (256u - t) + (b & 31u) * t) >> 8) & 31u;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}
static uint16_t ww_dim565(uint16_t c, uint32_t t) { return ww_mix565(c, 0, t); }

/* a direct-LCD 2 px circle, for the full-screen reactions (ww_ring draws on a canvas) */
static void ww_lcd_ring(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t i;
    if (r < 2)
        r = 2;
    for (i = 0; i < 128; i++) {
        int32_t seg = i >> 3, rem = (i & 7) * 32;
        int32_t co = WW_C16[seg] + (((WW_C16[(seg + 1) & 15] - WW_C16[seg]) * rem) >> 8);
        int32_t si = WW_S16[seg] + (((WW_S16[(seg + 1) & 15] - WW_S16[seg]) * rem) >> 8);
        lcd_fill(cx + (co * r) / 256, cy + (si * r) / 256, 2, 2, c);
    }
}

/* sweep a clean arc from the top clockwise; frac of 64 draws the whole ring,
 * thick = 2 draws two concentric 1px rings (a smooth 2px band) */
static void ww_ring(int32_t cx, int32_t cy, int32_t r, int32_t frac, uint16_t c, int32_t thick)
{
    int32_t t, lim = frac * 128 / 64;
    for (t = 0; t < lim; t++) {
        int32_t q = 12 * 256 + (t * 16 * 256) / 128;
        int32_t seg = (q >> 8) & 15, rem = q & 255;
        int32_t co = WW_C16[seg] + (((WW_C16[(seg + 1) & 15] - WW_C16[seg]) * rem) >> 8);
        int32_t si = WW_S16[seg] + (((WW_S16[(seg + 1) & 15] - WW_S16[seg]) * rem) >> 8);
        cv_rect(cx + (co * r) / 256, cy + (si * r) / 256, 1, 1, c);
        if (thick > 1)
            cv_rect(cx + (co * (r + 1)) / 256, cy + (si * (r + 1)) / 256, 1, 1, c);
    }
}

static void ww_draw_knobs(int32_t tilt)
{
    const ww_macro_t *m = ww_lead_macros();
    uint32_t k;
    cv_begin(240, 46, T_BG);
    for (k = 0; k < 4u; k++) {
        int32_t cx = (int32_t)k * 60 + 30, cy = 15, rr;
        uint32_t we = fm1_ms - ww_wob_t0;
        int32_t active = (k == ww_wob_k);
        int32_t grow = 0;
        uint16_t col, white;
        if (active) {                       /* pop out fast, then settle */
            if (we < 90u)
                grow = (int32_t)(we * 3u / 90u);
            else if (we < 240u)
                grow = 3 - (int32_t)((we - 90u) * 2u / 150u);
            else
                grow = 1;
        }
        col = active || ww_wob_k >= 4u ? WW_KCOL[k] : ww_dim565(WW_KCOL[k], 175);
        white = active || ww_wob_k >= 4u ? WW_WHITE : ww_dim565(WW_WHITE, 175);
        {
            int32_t span = (int32_t)m[k].hi - (int32_t)m[k].lo;
            int32_t v = trk[WW_LEAD_TRK].p[m[k].param];
            int32_t f = span > 0 ? ((v - m[k].lo) * 64) / span : 0;
            if (f < 0) f = 0;
            if (f > 64) f = 64;
            rr = 12 + grow;
            ww_ring(cx, cy, 14, 64, ww_dim565(WW_TRACK, active ? 0u : 90u), 2);
            ww_disc(cx, cy, rr, col);
            if (active)
                ww_ring(cx, cy, rr - 1, 64, WW_WHITE, 1);   /* the turned one gets a white rim */
            ww_ring(cx, cy, 14, f, white, 2);
            ww_icon(cx, cy, ww_pack_icons[ww_pack % (sizeof ww_pack_icons / sizeof ww_pack_icons[0])][k], col);
            cv_rect(cx - 1 + (active ? tilt : 0), cy - rr + 3, 2, 4, WW_DARK);
        }
    }
    cv_blit(0, 190);
}

/* repaint only the gaps and margins a knob reaction can have touched. The
 * content regions (title, buddy, chips, knobs) are fully overwritten by their
 * own blits; these gaps are background, so filling them cannot flash. Never
 * clear the whole panel here: on hardware that is a visible wipe. */
static void ww_clean_gaps(void)
{
    lcd_fill(0, 28, 240, 6, T_BG);      /* title -> buddy */
    lcd_fill(0, 34, 40, 100, T_BG);     /* left of the buddy */
    lcd_fill(200, 34, 40, 100, T_BG);   /* right of the buddy */
    lcd_fill(0, 134, 240, 14, T_BG);    /* buddy -> chips */
    lcd_fill(0, 148, 8, 34, T_BG);      /* chip margins */
    lcd_fill(116, 148, 8, 34, T_BG);
    lcd_fill(232, 148, 8, 34, T_BG);
    lcd_fill(0, 182, 240, 8, T_BG);     /* chips -> knobs */
}

static void ww_draw_static(uint8_t full)
{
    uint32_t k;
    if (full)
        lcd_fill(0, 0, 240, 240, T_BG);
    else
        ww_clean_gaps();

    cv_begin(240, 28, T_BG);
    cv_text(8, 3, &AF_M, "WILLWARE", T_TEXT);
    if (ww_chord_on)
        cv_text(140, 4, &AF_S, "CHRD", WW_YELLOW);
    if (ww_arp_on)
        cv_text(178, 4, &AF_S, "ARP", WW_PURPLE);
    if (song.playing) {
        cv_rect(206, 6, 8, 16, T_ACCENT);
        cv_rect(218, 6, 8, 16, T_ACCENT);
    } else {
        cv_line_t(206, 4, 206, 24, T_ACCENT, 3);
        cv_line_t(206, 4, 223, 14, T_ACCENT, 3);
        cv_line_t(206, 24, 223, 14, T_ACCENT, 3);
    }
    cv_blit(0, 0);

    /* pack + lead chips: colourful, with a little icon each */
    cv_begin(108, 34, T_BG);
    cv_rrect(0, 0, 108, 34, 8, WW_NEBULA, T_BG);
    cv_frame(1, 1, 106, 32, WW_CYAN);
    cv_rect(9, 9, 5, 5, WW_YELLOW);                /* a little "pack" of squares */
    cv_rect(16, 9, 5, 5, WW_GOLD);
    cv_rect(9, 16, 5, 5, WW_GOLD);
    cv_rect(16, 16, 5, 5, WW_YELLOW);
    cv_text(28, 4, &AF_S, "PACK", WW_CYAN);
    cv_text(28, 16, &AF_S, ww_packs[ww_pack].name, WW_WHITE);
    cv_blit(8, 148);
    cv_begin(108, 34, T_BG);
    cv_rrect(0, 0, 108, 34, 8, WW_NEBULA, T_BG);
    cv_frame(1, 1, 106, 32, WW_ORANGE);
    ww_disc(14, 13, 3, WW_GOLD);                   /* a little music note */
    cv_rect(16, 5, 2, 9, WW_GOLD);
    cv_text(28, 4, &AF_S, "LEAD", WW_ORANGE);
    {
        const engine_t *le = ENGINES[eng_idx(trk[WW_LEAD_TRK].eng_req)];
        const char *ln = le->npresets ? le->presets[trk[WW_LEAD_TRK].preset % le->npresets].name : "---";
        if (ww_pack == 3)
            ln = "E GUITAR";                    /* the rock lead, as the child hears it */
        else if (ww_pack == 2 && trk[WW_LEAD_TRK].eng_req == ENGI_PHYS &&
                 trk[WW_LEAD_TRK].preset == 2)
            ln = "GUITAR";                      /* modeled nylon, not the synth pluck */
        cv_text(28, 16, &AF_S, ln, WW_WHITE);
    }
    cv_blit(124, 148);

    ww_draw_knobs(0);
}

/* triangle wave in -amp..+amp over period ms */
static int32_t ww_wave(uint32_t t, uint32_t period, int32_t amp)
{
    uint32_t p;
    int32_t half, v;
    if (period < 2u)
        return 0;
    p = t % period;
    half = (int32_t)(period / 2u);
    v = (int32_t)(p < (uint32_t)half ? p : period - p);        /* 0..half */
    return (v * 2 - half) * amp / half;
}

/* PLUCK: a guitar, strings waving, notes floating up while you play.
 * Canvas 200x118 at (20,26). */

static void ww_draw_guitar(uint32_t t, int32_t bob, int32_t sway, uint8_t keys, uint8_t playing)
{
    int32_t i, y;
    int32_t amp = keys ? 3 : (playing ? 1 : 0);
    int32_t cx = 100 + sway;
    cv_begin(200, 118, T_BG);
    cv_rect(0, 86, 200, 32, WW_STAGE);                 /* soft stage glow */
    ww_disc(cx, 90 + bob, 50, WW_WOOD_DK);             /* body: dark rim */
    ww_disc(cx, 54 + bob, 38, WW_WOOD_DK);
    ww_disc(cx, 90 + bob, 47, WW_WOOD);                /* body: wood */
    ww_disc(cx, 54 + bob, 35, WW_WOOD);
    ww_disc(cx - 30, 70 + bob, 22, WW_WOOD);           /* waist fill */
    ww_disc(cx + 30, 70 + bob, 22, WW_WOOD);
    ww_disc(cx, 76 + bob, 16, WW_GOLD);                /* sound hole */
    ww_disc(cx, 76 + bob, 12, WW_HOLE);
    cv_rect(cx - 16, 105 + bob, 32, 6, WW_WOOD_DK);    /* bridge */
    cv_rect(cx - 8, 0, 16, 34 + bob, WW_CREAM);        /* neck */
    cv_rect(cx - 8, 20 + bob, 16, 2, WW_FRET);
    cv_rect(cx - 8, 28 + bob, 16, 2, WW_FRET);
    cv_rrect(cx - 13, 0, 26, 14, 6, WW_WOOD_DK, T_BG); /* headstock */
    ww_disc(cx - 16, 5, 3, WW_CREAM);                  /* pegs */
    ww_disc(cx + 16, 5, 3, WW_CREAM);
    for (i = 0; i < 4; i++) {                          /* waving strings */
        int32_t sx = cx - 6 + i * 4;
        for (y = 12; y < 108; y += 3) {
            int32_t off = ww_wave(t + (uint32_t)(y * 3) + (uint32_t)(i * 37), 16u, amp);
            cv_rect(sx + off, y + bob, 1, 3, WW_STRING);
        }
    }
    if (playing) {                                     /* strum sparks */
        ww_disc(cx - 40, 96 + bob, 4, WW_GOLD);
        ww_disc(cx + 44, 96 + bob, 3, WW_YELLOW);
    }
    if (keys) {                                        /* floating notes */
        for (i = 0; i < 3; i++) {
            uint32_t q = ((t / 55u) + (uint32_t)i * 5u) % 16u;
            int32_t ny = 44 - (int32_t)q * 4;
            int32_t nx = 150 + i * 12;
            if (ny > 2) {
                ww_disc(nx + 3, ny + 2, 4, WW_GOLD);
                cv_rect(nx + 6, ny - 11, 2, 13, WW_ORANGE);
            }
        }
    }
    cv_blit(20, 26);
}

static void ww_draw_ufo(uint32_t t, int32_t bob, int32_t sway, uint8_t keys, uint8_t playing)
{
    int32_t i;
    int32_t sq = ww_react_sq, face = ww_react_face;
    uint32_t ph = t / 90u;
    int32_t uc = 100 + sway, uy = 46 + bob;
    static const uint8_t SX[12] = { 10, 45, 78, 120, 150, 184, 30, 95, 165, 60, 135, 200 };
    static const uint8_t SY[12] = { 8, 60, 24, 96, 14, 70, 96, 40, 108, 20, 84, 50 };
    cv_begin(200, 118, T_BG);
    ww_disc(158, 26, 30, WW_NEBULA);                   /* faint nebula */
    for (i = 0; i < 12; i++) {                         /* coloured stars */
        int32_t sx = (int32_t)((SX[i] + ph * 3u) % 200u);
        uint16_t c = (i % 5 == 0) ? WW_YELLOW : (i % 3 == 0) ? WW_CYAN : WW_WHITE;
        ww_disc(sx, SY[i], (i % 4) ? 1 : 2, c);
    }
    if (keys) {                                        /* beam: wide cone + core */
        for (i = 0; i < 34; i++) {
            int32_t w = 8 + i * 2;
            cv_rect(uc - w, uy + 28 + i * 2, w * 2, 2, WW_BEAM);
            if (i < 22)
                cv_rect(uc - w / 2, uy + 28 + i * 2, w, 2, WW_CYAN);
        }
    }
    {
        int32_t sw = 148 - sq, sh = 32 + sq, sy = uy + 2 - sq / 2;
        cv_rrect(uc - sw / 2, sy, sw, sh, 16, WW_METAL, T_BG);     /* saucer: squash/stretch */
        cv_rrect(uc - 60, sy + 22, 120, 10, 5, WW_METAL_DK, T_BG);
    }
    ww_disc(uc, uy - 4, 26 + face * 2 / 255, WW_DOME);          /* dome */
    ww_disc(uc - 8, uy - 12, 9, WW_DOME_LT);
    {
        int32_t ew = 6 + face * 3 / 255;
        ww_disc(uc - 10, uy, ew, WW_DARK);                         /* alien eyes */
        ww_disc(uc + 10, uy, ew, WW_DARK);
        ww_disc(uc - 8, uy - 2, 2, WW_WHITE);
        ww_disc(uc + 12, uy - 2, 2, WW_WHITE);
        if (face)
            cv_rect(uc - 7, uy + 7, 14, 2 + face * 7 / 255, WW_DARK);   /* open mouth */
    }
    cv_rect(uc - 1, uy - 30 - face * 5 / 255, 3, 14, WW_METAL); /* antenna */
    ww_disc(uc, uy - 32 - face * 5 / 255, 5, WW_RED);
    for (i = 0; i < 7; i++) {                          /* rim lights */
        uint16_t c = ((ph + (uint32_t)i) % 3u == 0u) ?
                     (i % 3 == 0 ? WW_RED : i % 3 == 1 ? WW_YELLOW : WW_GREEN) : WW_METAL_DK;
        ww_disc(uc - 60 + i * 20, uy + 27, 4, c);
    }
    if (keys) {                                        /* notes riding the beam */
        for (i = 0; i < 3; i++) {
            uint32_t q = ((t / 60u) + (uint32_t)i * 6u) % 14u;
            int32_t ny = 108 - (int32_t)q * 5;
            int32_t nx = uc - 20 + i * 18;
            if (ny > uy + 30) {
                ww_disc(nx + 3, ny + 2, 3, WW_GOLD);
                cv_rect(nx + 5, ny - 9, 2, 11, WW_ORANGE);
            }
        }
    }
    (void)playing;
    cv_blit(20, 26);
}

/* SINE KEY: an upright piano lights its keys to the beat, a cat keeps time on top */
static void ww_draw_piano(uint32_t t, int32_t bob, int32_t sway, uint8_t keys, uint8_t playing)
{
    static const uint8_t BK[9] = { 6, 15, 33, 42, 51, 69, 78, 96, 105 };
    int32_t i, px = 92 + sway;
    uint32_t ph = t / 120u;
    int32_t catx = px + 30, caty = 12 + bob - (keys ? 4 : 0);
    cv_begin(200, 118, T_BG);
    cv_rect(0, 86, 200, 32, WW_STAGE);                    /* stage glow */
    cv_rect(px - 62, 104, 124, 5, WW_WOOD_DK);            /* shadow */
    cv_rrect(px - 60, 26 + bob, 120, 80, 8, WW_WOOD_DK, T_BG);
    cv_rrect(px - 54, 32 + bob, 108, 64, 6, WW_WOOD, T_BG);
    cv_rect(px - 52, 30 + bob, 104, 3, WW_CREAM);         /* top edge */
    cv_rect(px - 24, 38 + bob, 48, 20, WW_CREAM);         /* music sheet */
    for (i = 0; i < 3; i++)
        cv_rect(px - 20, 43 + i * 5 + bob, 40, 1, WW_FRET);
    cv_rect(px - 56, 84 + bob, 112, 16, WW_CREAM);        /* keyboard */
    for (i = 0; i <= 12; i++)
        cv_rect(px - 56 + i * 9, 84 + bob, 1, 16, WW_FRET);
    for (i = 0; i < 9; i++)
        cv_rect(px - 56 + BK[i], 84 + bob, 5, 9, WW_DARK);
    if (playing || keys) {                                /* keys light to the beat */
        int32_t base = (int32_t)(ph % 3u) * 2;
        for (i = 0; i < 3; i++) {
            int32_t ki = (base + i * 4) % 12;
            cv_rect(px - 56 + ki * 9 + 1, 84 + bob, 8, 16, WW_GOLD);
            if (keys)
                cv_rect(px - 56 + ki * 9 + 1, 86 + bob, 8, 3, WW_YELLOW);
        }
    }
    ww_disc(catx, caty + 17, 14, WW_ORANGE);              /* cat body */
    ww_disc(catx - 4, caty + 21, 6, WW_CREAM);            /* belly */
    cv_rect(catx - 8, caty + 27, 5, 4, WW_CREAM);         /* paws */
    cv_rect(catx + 3, caty + 27, 5, 4, WW_CREAM);
    ww_disc(catx, caty, 12, WW_ORANGE);                   /* head */
    cv_rect(catx - 12, caty - 9, 5, 10, WW_ORANGE);       /* ears */
    cv_rect(catx + 7, caty - 9, 5, 10, WW_ORANGE);
    cv_rect(catx - 11, caty - 9, 2, 4, WW_PINK);
    cv_rect(catx + 8, caty - 9, 2, 4, WW_PINK);
    if (keys || ((t / 500u) % 7u == 0u)) {                /* wide eyes when playing, else blink */
        ww_disc(catx - 4, caty, 2, WW_DARK);
        ww_disc(catx + 4, caty, 2, WW_DARK);
    } else {
        cv_rect(catx - 7, caty, 6, 1, WW_DARK);
        cv_rect(catx + 2, caty, 6, 1, WW_DARK);
    }
    ww_disc(catx, caty + 4, 1, WW_PINK);                  /* nose */
    cv_rect(catx - 15, caty + 2, 5, 1, WW_CREAM);         /* whiskers */
    cv_rect(catx + 10, caty + 2, 5, 1, WW_CREAM);
    for (i = 0; i < 6; i++) {                              /* waving tail */
        int32_t tx = catx + 14 + i * 4;
        int32_t ty = caty + 20 + ww_wave(t + (uint32_t)i * 40u, 90u, 6);
        ww_disc(tx, ty, 3, WW_ORANGE);
    }
    if (keys) {                                            /* floating notes */
        for (i = 0; i < 3; i++) {
            uint32_t q = ((t / 55u) + (uint32_t)i * 5u) % 16u;
            int32_t ny = 50 - (int32_t)q * 4;
            int32_t nx = 150 + i * 12;
            if (ny > 2) {
                ww_disc(nx + 3, ny + 2, 4, WW_GOLD);
                cv_rect(nx + 6, ny - 11, 2, 13, WW_ORANGE);
            }
        }
    }
    cv_blit(20, 26);
}

/* ACID: a bulldozer digs to the beat, tracks turning, blade lifting on key presses */
static void ww_draw_dozer(uint32_t t, int32_t bob, int32_t sway, uint8_t keys, uint8_t playing)
{
    int32_t i, tx = 96 + sway;
    int32_t base = 84 + bob - (keys ? 4 : 0);
    int32_t lift = keys ? 10 : 0;
    int32_t bx = tx + 50, by = base - 44 - lift;
    uint32_t scroll = t / (keys ? 40u : (playing ? 60u : 90u));
    cv_begin(200, 118, T_BG);
    cv_rect(0, 100, 200, 18, WW_STAGE);                    /* ground */
    for (i = 0; i < 6; i++)
        cv_rect(6 + i * 34, 101, 22, 2, WW_METAL_DK);      /* road dashes */
    if (playing || keys) {                                 /* dust behind the tracks */
        for (i = 0; i < 3; i++) {
            uint32_t q = (t / 70u + (uint32_t)i * 4u) % 12u;
            int32_t sx = tx - 62 - (int32_t)q * 4;
            int32_t sy = base + 2 - (int32_t)q * 2;
            ww_disc(sx, sy, 6 - (int32_t)q / 3, WW_METAL_DK);
        }
    }
    cv_rrect(tx - 56, base, 112, 18, 9, WW_DARK, T_BG);          /* tracks */
    cv_rrect(tx - 52, base + 3, 104, 12, 6, WW_METAL_DK, T_BG);
    for (i = 0; i < 7; i++) {                              /* rolling tread blocks */
        int32_t x = tx - 52 + (int32_t)((scroll * 6u + (uint32_t)i * 15u) % 104u);
        cv_rect(x, base + 4, 6, 10, WW_DARK);
    }
    cv_rrect(tx - 46, base - 38, 92, 30, 6, WW_GOLD, T_BG);      /* body */
    cv_rect(tx - 44, base - 36, 30, 9, WW_YELLOW);         /* hood highlight */
    cv_rrect(tx - 14, base - 60, 40, 26, 5, WW_GOLD, T_BG);      /* cab */
    cv_rect(tx - 8, base - 56, 26, 14, WW_CYAN);           /* window */
    cv_rect(tx - 44, base - 20, 88, 3, WW_METAL_DK);       /* chassis line */
    cv_rect(tx - 40, base - 58, 5, 22, WW_METAL_DK);       /* exhaust stack */
    if (playing || keys) {                                 /* smoke */
        for (i = 0; i < 3; i++) {
            uint32_t q = (t / 60u + (uint32_t)i * 5u) % 10u;
            ww_disc(tx - 38, base - 62 - (int32_t)q * 3, 4 - (int32_t)q / 4, WW_METAL);
        }
    }
    cv_rect(tx + 38, by + 10, 16, 5, WW_METAL_DK);         /* blade arms */
    cv_rect(tx + 38, by + 28, 16, 5, WW_METAL_DK);
    cv_rrect(bx, by, 14, 46, 5, WW_METAL, T_BG);           /* blade */
    cv_rect(bx + 2, by + 2, 10, 3, WW_WHITE);
    cv_rect(bx + 2, by + 40, 10, 3, WW_METAL_DK);
    cv_rect(tx + 6, base - 66, 4, 6, WW_METAL_DK);         /* beacon */
    ww_disc(tx + 8, base - 68, 3, ((t / 250u) & 1u) ? WW_ORANGE : WW_RED);
    if (keys) {                                            /* sparks while working */
        for (i = 0; i < 3; i++)
            ww_disc(tx - 34 + i * 30, base + 16, 2, WW_YELLOW);
    }
    cv_blit(20, 26);
}

/* full-screen takeover while a knob turns. Drawn straight on the panel
 * (lcd_fill), so it may take the whole 240x240. */
/* the character reacts to a knob turn, contained to its region */
static void ww_draw_react(uint8_t kind, uint32_t e, int16_t val)
{
    static const int8_t DX[8] = {1,0,-1,0, 1,-1,-1,1};
    static const int8_t DY[8] = {0,1,0,-1, 1,1,-1,-1};
    int32_t i, cx = 120, cy = 86;
    uint16_t ac = WW_KCOL[ww_anim_knob & 3u];      /* the knob's own colour */
    uint32_t p = e * 256u / WW_REACT_MS;
    int32_t amt = ww_anim_amt;                     /* 0..255: the knob's position */
    (void)val;
    if (kind == WW_AN_SUN) {                 /* BRIGHT: a burst that grows with the setting */
        int32_t reach = 10 + amt * 48 / 255;
        int32_t rays = amt < 96 ? 4 : 8;             /* 4 cardinal, then all 8 */
        int32_t sz = 3 + amt * 5 / 255;
        int32_t flash = 5 + amt * 15 / 255;
        if (e < 70u)
            lcd_fill(cx - flash / 2, cy - flash / 2, flash, flash, WW_WHITE);
        for (i = 0; i < rays; i++) {
            int32_t r = 8 + (int32_t)(p * (uint32_t)reach / 256u);
            uint16_t c = (i & 3) == 0 ? WW_WHITE : ww_mix565(ac, WW_WHITE, (uint32_t)amt / 2u);
            lcd_fill(cx + DX[i] * r - sz / 2, cy + DY[i] * r - sz / 2, sz, sz, c);
            if (amt > 120 && (i & 1))
                lcd_fill(cx + DX[i] * (r - reach / 4) - 1, cy + DY[i] * (r - reach / 4) - 1,
                         3, 3, WW_YELLOW);
        }
        ww_lcd_ring(cx, cy, 12 + (int32_t)(p * (uint32_t)reach / 256u), ww_dim565(ac, 90));
    } else if (kind == WW_AN_ECHO) {          /* ECHO: more rings and a wider sweep at 100 % */
        int32_t rings = 1 + amt * 2 / 255;
        int32_t reach = 12 + amt * 64 / 255;
        int32_t env = 80 + amt * 176 / 255;      /* low positions also expand less */
        for (i = 0; i < rings; i++) {
            uint32_t q = e + (uint32_t)i * 70u;
            if (q < 560u) {
                int32_t base = 8 + (int32_t)(q * (uint32_t)reach / 560u);
                int32_t rr = 8 + (base - 8) * env / 256;
                uint16_t c = ww_mix565(WW_WHITE, ac, q * 160u / 560u);
                c = ww_dim565(c, q * 70u / 560u);
                ww_lcd_ring(cx, cy, rr, c);
                if (i == 0 && rr > 5)
                    ww_lcd_ring(cx, cy, rr - 3, ww_dim565(c, 120));
            }
        }
    } else if (kind == WW_AN_ROCKET) {        /* SPACE: a centred spiral of stars, not a rocket */
        int32_t n = 6 + amt * 10 / 255;
        int32_t reach = 14 + amt * 48 / 255;
        int32_t spin = 6 + amt * 24 / 255;
        int32_t sz = 2 + amt * 3 / 255;
        int32_t base = 8 + (int32_t)(e * (uint32_t)reach / WW_REACT_MS);
        if (e < 60u)
            lcd_fill(cx - 6, cy - 6, 12, 12, WW_WHITE);        /* a little core flash */
        for (i = 0; i < n; i++) {
            int32_t dir = (i * 64 / n + (int32_t)(e * (uint32_t)spin / 100u) +
                           (ww_anim_dir < 0 ? 32 : 0)) & 63;
            int32_t seg = dir >> 2, rem = (dir & 3) * 64;
            int32_t co = WW_C16[seg] + (((WW_C16[(seg + 1) & 15] - WW_C16[seg]) * rem) >> 8);
            int32_t si = WW_S16[seg] + (((WW_S16[(seg + 1) & 15] - WW_S16[seg]) * rem) >> 8);
            int32_t r = base + (i % 4) * (2 + amt / 85);       /* a loose spiral, not a ring */
            int32_t x = cx + co * r / 256;
            int32_t y = cy + si * r / 256;
            uint16_t c = (i & 3) == 0 ? WW_WHITE : (i & 3) == 1 ? ac :
                         (i & 3) == 2 ? WW_CYAN : WW_GOLD;
            lcd_fill(x - sz / 2, y - sz / 2, sz, sz, c);
            if (amt > 140) {                                    /* a short tail */
                int32_t tr = r > 8 ? r - 6 : 2;
                lcd_fill(cx + co * tr / 256, cy + si * tr / 256, 2, 2, ww_dim565(c, 120));
            }
        }
    } else {                                  /* WOBBLE: wider and taller at 100 % */
        int32_t amp = 2 + amt * 34 / 255;
        int32_t dots = 3 + amt * 6 / 255;
        int32_t span = 36 + amt * 168 / 255;
        int32_t sz = 2 + amt * 5 / 255;
        for (i = 0; i < dots; i++) {
            int32_t x = ww_anim_dir > 0 ? cx - span / 2 + i * span / (dots - 1)
                                        : cx + span / 2 - i * span / (dots - 1);
            int32_t y = cy + ww_wave(e * (1u + (uint32_t)amt / 128u) + (uint32_t)i * 35u,
                                     80u, amp);
            lcd_fill(x, y, sz, sz, (i & 1) ? WW_WHITE : ac);
            if (amt > 120)
                lcd_fill(x + 1, y + sz + 2, 2, 2, ww_dim565(ac, 100));
        }
    }
    lcd_sync();
}

static int ww_ui_draw(void)
{
    uint32_t k, sig, csig, ksig;
    static uint32_t ww_sig = 0xFFFFFFFFu, ww_csig = 0xFFFFFFFFu, ww_ksig = 0xFFFFFFFFu;
    static uint8_t ww_drawn;
    uint32_t beat, ph;
    int32_t bob = 0, mouth = 3, blink;
    if (!ww_mode)
        return 0;
    if (song.octave < -1) song.octave = -1;
    else if (song.octave > 1) song.octave = 1;
    song.sel = WW_LEAD_TRK;                 /* keys always play the lead */

    /* a lead change previews its new voice once (after the preset's panic settles) */
    if (ww_aud_state == 1u && fm1_ms - ww_aud_t0 > 30u) {
        trk_note_on(&trk[WW_LEAD_TRK], 69u, 112u);
        ww_aud_t0 = fm1_ms;
        ww_aud_state = 2u;
    } else if (ww_aud_state == 2u && fm1_ms - ww_aud_t0 > 200u) {
        trk_note_off(&trk[WW_LEAD_TRK], 69u);
        ww_aud_state = 0u;
    }

    /* a turn ends after a short idle: settle the knob strip once */
    if (ww_wob_k < 4u && fm1_ms - ww_wob_last >= 250u)
        ww_wob_k = 0xFF;

    /* static chrome: only when the pack, lead or transport changes */
    sig = song.playing ? 1u : 0u;
    sig = sig * 131u + (uint32_t)ww_pack;
    sig = sig * 131u + (uint16_t)trk[WW_LEAD_TRK].preset;
    sig = sig * 131u + (uint32_t)((ww_chord_on ? 1u : 0u) | (ww_arp_on ? 2u : 0u));
    if (ui.force || sig != ww_sig) {
        uint8_t full = (uint8_t)(!ww_drawn || ui.force);
        ww_drawn = 1;
        ww_sig = sig;
        ww_csig = 0xFFFFFFFFu;          /* force the character with it */
        ww_draw_static(full);
        ww_ksig = 0xFFFFFFFFu;          /* then the strip with it */
    }

    /* the knob strip alone: macros, knob highlight and the turn wobble */
    {
        const ww_macro_t *m = ww_lead_macros();
        ksig = (uint32_t)ww_last_k;
        for (k = 0; k < 4u; k++)
            ksig = ksig * 131u + (uint16_t)trk[WW_LEAD_TRK].p[m[k].param];
        if (ww_wob_k < 4u)
            ksig ^= ((uint32_t)(fm1_ms / 33u) * 7u);   /* ~30 fps while turning */
        if (ksig != ww_ksig) {
            ww_ksig = ksig;
            ww_draw_knobs(ww_wob_k < 4u ? ww_wave(fm1_ms, 90u, 5) : 0);
        }
    }

    /* the buddy: beat-synced bob + mouth, occasional blink, excited by keys */
    beat = song.g[G_BPM] > 0 ? 60000u / (uint32_t)song.g[G_BPM] : 500u;
    ph = beat ? fm1_ms % beat : 0u;
    if (song.playing) {
        if (ph < beat / 10u)
            bob = -6;
        else if (ph < beat / 5u)
            bob = -3;
        mouth = ph < beat / 6u ? 10 : 3;
    } else {
        mouth = 2;
    }
    blink = ((fm1_ms / 90u) % 43u) < 2u;
    {   /* reaction envelope: squash 0.85Y, stretch 1.15, then settle */
        uint32_t re = ww_anim_on ? fm1_ms - ww_anim_t0 : 1000u;
        if (re < 80u) {
            ww_react_face = 255;
            ww_react_sq = -(int16_t)(re * 10u / 80u);
        } else if (re < 220u) {
            ww_react_face = (uint8_t)(255u - (re - 80u) * 200u / 140u);
            ww_react_sq = (int16_t)(-10 + (int32_t)((re - 80u) * 21u / 140u));
        } else if (re < 320u) {
            ww_react_face = (uint8_t)(55u - (re - 220u) * 55u / 100u);
            ww_react_sq = (int16_t)(11 - (int32_t)((re - 220u) * 11u / 100u));
        } else {
            ww_react_face = 0;
            ww_react_sq = 0;
        }
    }
    {
        int32_t eyeh = blink ? 3 : 16, keys = fm1_in.notes != 0;
        int32_t sway = 0, arm = 0, dot = 0;
        int32_t pi = trk[WW_LEAD_TRK].preset;
        uint8_t scene = 0xFF;           /* the pack's (or the instrument's) little show */
        if (ww_pack == 3)
            scene = 4;                  /* ROCK: bulldozer */
        else if (ww_pack == 2)
            scene = 8;                  /* BOSSA: nylon guitar */
        else if (pi == 8)
            scene = 8;                  /* PLUCK: guitar */
        else if (pi == 5)
            scene = 5;                  /* SINE KEY: piano */
        else if (pi == 0)
            scene = 0;                  /* SAW LEAD: UFO */
        uint8_t special = (uint8_t)(scene != 0xFF);
        if (song.playing && beat) {
            sway = (ph < beat / 2u) ? -3 : 3;       /* side-to-side sway */
            arm = (ph < beat / 5u) ? -8 : 0;        /* arms raise on the beat */
            dot = (int32_t)((fm1_ms % beat) * 4u / beat);
        }
        if (keys) {                     /* a key is down: wide eyes, big grin, hop */
            eyeh = 20;
            mouth = 13;
            bob -= 4;
        }
        if (ww_anim_on) {               /* every knob turn gets a quick body hop */
            uint32_t re = ((fm1_ms - ww_anim_t0) / 33u) * 33u;
            int32_t hop;
            if (re < 60u)
                hop = -(int32_t)(re * 14u / 60u);
            else if (re < 150u)
                hop = -14 + (int32_t)((re - 60u) * 16u / 90u);
            else if (re < 240u)
                hop = 2 - (int32_t)((re - 150u) * 2u / 90u);
            else
                hop = 0;
            bob += hop;
            if (re < 90u)
                sway += 2;
            else if (re < 180u)
                sway -= 2;
        }
        if (special) {
            /* smooth animation: redraw ~30 fps with time in the signature */
            csig = 0x80000000u ^ ((uint32_t)(fm1_ms / 33u) * 7u) ^ ((uint32_t)scene << 12) ^
                   (keys ? 2u : 0u) ^ (song.playing ? 1u : 0u);
            if (csig != ww_csig) {
                ww_csig = csig;
                if (scene == 8)
                    ww_draw_guitar(fm1_ms, bob, sway, (uint8_t)keys, (uint8_t)song.playing);
                else if (scene == 5)
                    ww_draw_piano(fm1_ms, bob, sway, (uint8_t)keys, (uint8_t)song.playing);
                else if (scene == 4)
                    ww_draw_dozer(fm1_ms, bob, sway, (uint8_t)keys, (uint8_t)song.playing);
                else
                    ww_draw_ufo(fm1_ms, bob, sway, (uint8_t)keys, (uint8_t)song.playing);
            }
        } else {
            csig = (uint32_t)(bob + 20) * 10000u + (uint32_t)(sway + 4) * 1000u +
                   (uint32_t)(arm + 8) * 100u + (uint32_t)mouth * 10u + (uint32_t)eyeh +
                   (uint32_t)dot * 500u + (keys ? 1000000u : 0u) + (song.playing ? 2000000u : 0u);
            if (ww_anim_on)
                csig ^= (uint32_t)(fm1_ms / 33u) * 7u;   /* animate the buddy during a reaction */
            if (csig != ww_csig) {
                ww_csig = csig;
                ww_draw_char(bob, sway, arm, mouth, eyeh, dot, (uint8_t)song.playing, (uint8_t)keys);
            }
        }
    }
    if (ww_anim_on) {                       /* the character reacts to the knob turn */
        uint32_t e = fm1_ms - ww_anim_t0;
        if (e < WW_REACT_MS) {
            ww_draw_react(ww_anim_kind, e, ww_anim_val);
        } else {
            ww_anim_on = 0;
            ww_sig = 0xFFFFFFFFu;           /* chrome/buddy redraw, cleared */
            ww_csig = 0xFFFFFFFFu;
        }
    }
    return 1;
}
#else
/* host UI tests: no screen, no macros */
static int ww_ui_on(void) { return 0; }
static int ww_ui_draw(void) { return 0; }
static void ww_ui_macro(uint32_t k, int32_t s) { (void)k; (void)s; }
static void ww_ui_lead_step(int32_t s) { (void)s; }
static void ww_ui_pack_step(int32_t s) { (void)s; }
#endif /* WILLWARE_NO_UI */

#endif /* WILLWARE_OFF */

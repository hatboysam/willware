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
    ww_apply_pack(0);               /* TECHNO */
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
    cv_begin(240, 38, T_BG);
    for (k = 0; k < 4u; k++) {
        int32_t cx = (int32_t)k * 60 + 30, cy = 19, rr;
        uint32_t we = fm1_ms - ww_wob_t0;
        int32_t active = (k == ww_wob_k);
        int32_t grow = 0;
        uint16_t face, arc;
        if (active) {                       /* pop out fast, then settle */
            if (we < 90u)
                grow = (int32_t)(we * 3u / 90u);
            else if (we < 240u)
                grow = 3 - (int32_t)((we - 90u) * 2u / 150u);
            else
                grow = 1;
        }
        /* quiet white/grey knobs so the scene keeps the colour */
        face = active || ww_wob_k >= 4u ? WW_WHITE : ww_dim565(WW_WHITE, 140);
        arc = active || ww_wob_k >= 4u ? WW_WHITE : ww_mix565(WW_TRACK, WW_WHITE, 140);
        {
            int32_t span = (int32_t)m[k].hi - (int32_t)m[k].lo;
            int32_t v = trk[WW_LEAD_TRK].p[m[k].param];
            int32_t f = span > 0 ? ((v - m[k].lo) * 64) / span : 0;
            if (f < 0) f = 0;
            if (f > 64) f = 64;
            rr = 12 + grow;
            ww_ring(cx, cy, 14, 64, ww_dim565(WW_TRACK, active ? 0u : 90u), 2);
            ww_disc(cx, cy, rr, face);
            if (active)
                ww_ring(cx, cy, rr - 1, 64, WW_WHITE, 1);   /* the turned one gets a white rim */
            ww_ring(cx, cy, 14, f, arc, 2);
            ww_icon(cx, cy, ww_pack_icons[ww_pack % (sizeof ww_pack_icons / sizeof ww_pack_icons[0])][k], face);
            cv_rect(cx - 1 + (active ? tilt : 0), cy - rr + 3, 2, 4, WW_DARK);
        }
    }
    cv_blit(0, 202);
}

/* transient pack + lead labels after a change; drawn into the scene canvas so
 * the whole picture goes out in one atomic blit (no top-of-screen flicker). */
static uint8_t ww_flash_on;
static uint32_t ww_flash_t0;

static void ww_draw_flash_overlay(void)
{
    const engine_t *le = ENGINES[eng_idx(trk[WW_LEAD_TRK].eng_req)];
    const char *ln = le->npresets ? le->presets[trk[WW_LEAD_TRK].preset % le->npresets].name : "---";
    if (!ww_flash_on)
        return;
    if (ww_pack == 3)
        ln = "E GUITAR";
    else if (ww_pack == 2 && trk[WW_LEAD_TRK].eng_req == ENGI_PHYS &&
             trk[WW_LEAD_TRK].preset == 2)
        ln = "GUITAR";

    cv_rrect(4, 8, 116, 26, 7, WW_NEBULA, T_BG);
    cv_frame(5, 9, 114, 24, WW_CYAN);
    cv_rect(12, 16, 4, 4, WW_YELLOW);
    cv_rect(17, 16, 4, 4, WW_GOLD);
    cv_rect(12, 21, 4, 4, WW_GOLD);
    cv_rect(17, 21, 4, 4, WW_YELLOW);
    cv_text(26, 13, &AF_S, "PACK", WW_CYAN);
    cv_text(60, 13, &AF_S, ww_packs[ww_pack].name, WW_WHITE);

    cv_rrect(120, 8, 116, 26, 7, WW_NEBULA, T_BG);
    cv_frame(121, 9, 114, 24, WW_ORANGE);
    ww_disc(133, 23, 4, WW_GOLD);
    cv_rect(135, 13, 2, 11, WW_GOLD);
    cv_text(142, 13, &AF_S, "LEAD", WW_ORANGE);
    cv_text(176, 13, &AF_S, ln, WW_WHITE);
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

/* BOSSA: a guitar on a warm veranda at sunset, with a little bird on the
 * headstock, string lights and a plant. Notes flash the strings and sound hole,
 * send a ring and sparkles, and make the bird hop. */
static void ww_draw_guitar(uint32_t t, int32_t bob, int32_t sway, uint8_t keys, uint8_t playing)
{
    static uint8_t prev_keys;
    static uint32_t burst_t0;
    uint16_t sky_top = WW_RGB(30, 24, 68);
    uint16_t sky_mid = WW_RGB(118, 58, 94);
    uint16_t sky_low = WW_RGB(232, 126, 82);
    uint16_t sun = WW_RGB(255, 214, 140);
    uint16_t hills = WW_RGB(52, 34, 74);
    uint16_t floor_dk = WW_RGB(48, 30, 32);
    uint16_t floor = WW_RGB(92, 54, 38);
    uint16_t rug = WW_RGB(150, 54, 76);
    uint16_t wood = WW_WOOD, wood_dk = WW_WOOD_DK, cream = WW_CREAM;
    uint16_t fret = WW_RGB(70, 44, 30), leaf = WW_GREEN;
    uint16_t accent = WW_CYAN, accent2 = WW_PINK;
    int32_t i, y, amp = keys ? 4 : (playing ? 1 : 0);
    int32_t cx = 104 + sway;
    int32_t burst = 0, be = 0, hop = 0;
    uint32_t since;

    if (keys && !prev_keys)
        burst_t0 = t;
    prev_keys = keys;
    since = t - burst_t0;
    if (since < 450u) {
        be = (int32_t)since;
        burst = 450 - be;
        if (be < 225)
            hop = be * 7 / 225;
        else
            hop = (450 - be) * 7 / 225;
    }

    cv_begin(240, 194, sky_top);
    for (y = 0; y < 146; y++) {
        uint16_t c = y < 74 ? ww_mix565(sky_top, sky_mid, (uint32_t)y * 256u / 74u)
                            : ww_mix565(sky_mid, sky_low, (uint32_t)(y - 74) * 256u / 72u);
        cv_rect(0, y, 240, 1, c);
    }
    for (i = 0; i < 14; i++) {
        int32_t sx = 8 + (int32_t)(((uint32_t)i * 53u + (uint32_t)(i * i) * 7u) % 224u);
        int32_t sy = 4 + (int32_t)(((uint32_t)i * 29u + (uint32_t)(i * i) * 3u) % 68u);
        if (((t / 170u + (uint32_t)i * 5u) % 9u) == 0u)
            continue;
        cv_rect(sx, sy, 2, 2, i % 3 == 0 ? WW_CYAN : sun);
    }
    {
        int32_t sx = 176, sy = 104;
        ww_disc(sx, sy, 34, ww_mix565(sky_mid, sun, 30u));
        ww_disc(sx, sy, 29, ww_mix565(sky_low, sun, 70u));
        ww_disc(sx, sy, 24, sun);
    }
    ww_disc(18, 162, 54, hills);
    ww_disc(224, 166, 62, hills);

    /* string lights across the top */
    for (i = 0; i <= 30; i++) {
        int32_t x = i * 8;
        int32_t ly = 12 + (x * (240 - x)) / 1000;
        cv_rect(x, ly, 8, 1, ww_dim565(WW_WOOD_DK, 60u));
    }
    for (i = 0; i < 9; i++) {
        int32_t x = 14 + i * 26;
        int32_t ly = 12 + (x * (240 - x)) / 1000 + 4;
        uint16_t c = i % 3 == 0 ? WW_YELLOW : i % 3 == 1 ? WW_ORANGE : accent;
        if (burst && ((i + be / 60) & 1))
            c = accent2;
        if (((t / 180u + (uint32_t)i * 3u) % 7u) == 0u)
            continue;
        ww_disc(x, ly, 6, ww_mix565(sky_top, c, 40u));
        ww_disc(x, ly, 3, c);
    }

    /* veranda floor and rug */
    for (y = 146; y < 194; y++) {
        uint16_t c;
        if (y < 156)
            c = ww_mix565(floor_dk, floor, (uint32_t)(y - 146) * 256u / 10u);
        else if (y < 184)
            c = floor;
        else
            c = ww_mix565(floor, floor_dk, (uint32_t)(y - 184) * 256u / 10u);
        cv_rect(0, y, 240, 1, c);
    }
    for (y = 158; y < 194; y += 12)
        cv_rect(0, y, 240, 1, ww_dim565(floor_dk, 50u));
    cv_rrect(34, 164, 172, 28, 14, ww_mix565(rug, floor, 40u), floor_dk);
    cv_rrect(42, 168, 156, 20, 10, rug, ww_mix565(rug, floor, 40u));

    /* plant on the right */
    cv_rrect(202, 172, 28, 16, 4, WW_ORANGE, floor);
    cv_rect(202, 172, 28, 4, ww_mix565(WW_ORANGE, cream, 60u));
    for (i = 0; i < 6; i++) {
        int32_t lx = 216 + (i - 3) * 7 + (int32_t)ww_wave(t + (uint32_t)i * 70u, 900u, 2);
        int32_t ly = 136 + (i & 1) * 10 - (burst ? 2 : 0);
        cv_line_t(216, 172, lx, ly, leaf, 2);
        ww_disc(lx, ly, 4, leaf);
        ww_disc(lx - 1, ly - 1, 2, ww_mix565(leaf, cream, 80u));
    }

    /* guitar body: dark rim, cream binding, warm wood */
    ww_disc(cx, 146 + bob, 52, wood_dk);
    ww_disc(cx, 102 + bob, 40, wood_dk);
    ww_disc(cx - 30, 118 + bob, 22, wood_dk);
    ww_disc(cx + 30, 118 + bob, 22, wood_dk);
    ww_disc(cx, 146 + bob, 49, cream);
    ww_disc(cx, 102 + bob, 37, cream);
    ww_disc(cx - 30, 118 + bob, 19, cream);
    ww_disc(cx + 30, 118 + bob, 19, cream);
    ww_disc(cx, 146 + bob, 46, wood);
    ww_disc(cx, 102 + bob, 34, wood);
    ww_disc(cx - 30, 118 + bob, 16, wood);
    ww_disc(cx + 30, 118 + bob, 16, wood);
    ww_disc(cx, 126 + bob, 22, cream);                 /* rosette */
    ww_disc(cx, 126 + bob, 19, wood_dk);
    ww_disc(cx, 126 + bob, 16, WW_HOLE);
    cv_rrect(cx - 24, 162 + bob, 48, 8, 3, wood_dk, wood);
    cv_rect(cx - 18, 164 + bob, 36, 2, cream);

    /* fretboard, headstock and pegs */
    cv_rect(cx - 11, 34, 22, 74, fret);
    for (y = 46; y < 96; y += 10)
        cv_rect(cx - 11, y, 22, 2, cream);
    ww_disc(cx, 72, 2, cream);
    cv_rrect(cx - 17, 16, 34, 22, 8, wood_dk, sky_mid);
    cv_rrect(cx - 14, 18, 28, 18, 6, wood, wood_dk);
    for (i = 0; i < 3; i++) {
        ww_disc(cx - 20, 22 + i * 6, 3, cream);
        ww_disc(cx + 20, 22 + i * 6, 3, cream);
    }

    /* strings */
    {
        uint16_t str = keys ? WW_WHITE : cream;
        for (i = 0; i < 6; i++) {
            int32_t sx = cx - 10 + i * 4;
            for (y = 36; y < 168; y += 3) {
                int32_t off = ww_wave(t + (uint32_t)(y * 3) + (uint32_t)(i * 37), 18u, amp);
                cv_rect(sx + off, y + bob, 1, 4, str);
            }
        }
    }

    /* little bird on the headstock */
    {
        int32_t birdx = cx + 10, birdy = 12 - hop + (int32_t)ww_wave(t, 900u, 1);
        cv_rect(birdx - 10, birdy - 2, 7, 4, cream);
        ww_disc(birdx, birdy, 5, cream);
        cv_rect(birdx - 3, birdy - 2, 4, 3, ww_mix565(cream, wood, 80u));
        ww_disc(birdx + 6, birdy - 4, 4, cream);
        cv_rect(birdx + 10, birdy - 4, 3, 3, WW_ORANGE);
        cv_rect(birdx + 6, birdy - 6, 2, 2, wood_dk);
        if (burst) {
            cv_line_t(birdx - 4, birdy - 3, birdx - 9, birdy - 8, cream, 2);
            cv_line_t(birdx + 1, birdy - 4, birdx + 1, birdy - 11, cream, 2);
        }
    }

    /* floating notes and the note burst */
    if (keys || burst) {
        for (i = 0; i < 4; i++) {
            uint32_t q = ((t / 55u) + (uint32_t)i * 5u) % 20u;
            int32_t ny = 118 - (int32_t)q * 5;
            int32_t nx = 176 + i * 11;
            if (ny > 20) {
                ww_disc(nx + 4, ny + 3, 5, WW_GOLD);
                cv_rect(nx + 8, ny - 14, 2, 17, WW_ORANGE);
            }
        }
    }
    if (burst) {
        uint32_t q = (uint32_t)be * 255u / 450u;
        int32_t rr = 28 + be * 24 / 450;
        ww_ring(cx, 126 + bob, rr, 64, ww_mix565(accent, sky_low, q), 2);
        for (i = 0; i < 8; i++) {
            int32_t an = i * 11 + be / 18;
            int32_t sx = cx + (int32_t)ww_wave((uint32_t)an * 200u, 1000u, 34);
            int32_t sy = 126 + bob - be * 30 / 450 - (i & 1) * 7;
            ww_disc(sx, sy, 3, (i & 1) ? accent2 : WW_YELLOW);
        }
    }
    ww_draw_flash_overlay();
    cv_blit(0, 0);
}

/* TECHNO: a friendly UFO over a little night hill with a lit house and a tree.
 * Notes open the beam, flash the rim lights, light the house window and send a
 * bright ring and sparkles around the saucer. */
static void ww_draw_ufo(uint32_t t, int32_t bob, int32_t sway, uint8_t keys, uint8_t playing)
{
    static uint8_t prev_keys;
    static uint32_t burst_t0;
    uint16_t space_top = WW_RGB(8, 10, 30);
    uint16_t space_mid = WW_RGB(26, 20, 64);
    uint16_t space_low = WW_RGB(54, 34, 96);
    uint16_t nebula = WW_RGB(74, 36, 120);
    uint16_t planet = WW_RGB(74, 180, 170);
    uint16_t planet_dk = WW_RGB(36, 100, 120);
    uint16_t hill = WW_RGB(22, 52, 64);
    uint16_t hill_lt = WW_RGB(38, 84, 82);
    uint16_t house = WW_RGB(42, 30, 62);
    uint16_t window = WW_RGB(255, 214, 140);
    uint16_t moon = WW_RGB(255, 238, 198);
    uint16_t tree = WW_RGB(30, 86, 74);
    uint16_t accent = WW_CYAN, accent2 = WW_PINK, yellow = WW_YELLOW;
    int32_t i, y;
    int32_t sq = ww_react_sq, face = ww_react_face;
    int32_t burst = 0, be = 0, hop = 0;
    uint32_t since, ph = t / (playing ? 70u : 110u);
    int32_t uc = 120 + sway, uy = 80 + bob;
    uint16_t sky_p = ww_mix565(space_top, space_mid, 50u * 256u / 80u);

    if (keys && !prev_keys)
        burst_t0 = t;
    prev_keys = keys;
    since = t - burst_t0;
    if (since < 450u) {
        be = (int32_t)since;
        burst = 450 - be;
        if (be < 225)
            hop = be * 6 / 225;
        else
            hop = (450 - be) * 6 / 225;
        uy -= hop;
    }

    cv_begin(240, 194, space_top);
    for (y = 0; y < 166; y++) {
        uint16_t c = y < 80 ? ww_mix565(space_top, space_mid, (uint32_t)y * 256u / 80u)
                            : ww_mix565(space_mid, space_low, (uint32_t)(y - 80) * 256u / 86u);
        cv_rect(0, y, 240, 1, c);
    }
    ww_disc(196, 42, 46, ww_mix565(space_top, nebula, 80u));
    ww_disc(196, 42, 30, nebula);
    ww_disc(196, 42, 16, ww_mix565(nebula, accent2, 70u));

    for (i = 0; i < 30; i++) {
        int32_t sx = 4 + (int32_t)(((uint32_t)i * 53u + (uint32_t)(i * i) * 7u) % 232u);
        int32_t sy = 4 + (int32_t)(((uint32_t)i * 29u + (uint32_t)(i * i) * 3u) % 148u);
        int32_t tw = (int32_t)((t / 150u + (uint32_t)i * 5u) % 11u);
        uint16_t c = tw == 0 ? ww_mix565(space_top, moon, 70u) : i % 4 == 0 ? yellow : i % 3 == 0 ? accent : moon;
        if (tw == 0)
            continue;
        if (i % 6 == 0) {
            cv_rect(sx - 1, sy, 3, 1, c);
            cv_rect(sx, sy - 1, 1, 3, c);
        } else
            cv_rect(sx, sy, 1 + (i % 3 == 0), 1 + (i % 3 == 0), c);
    }

    /* crescent planet and a tiny moon */
    ww_disc(44, 50, 27, planet_dk);
    ww_disc(44, 50, 25, planet);
    ww_disc(54, 44, 23, sky_p);
    ww_disc(82, 30, 4, moon);
    ww_disc(82, 30, 2, ww_mix565(sky_p, moon, 100u));

    /* night hills, a little lit house and a tree */
    cv_rect(0, 176, 240, 18, hill);
    ww_disc(36, 208, 48, hill);
    ww_disc(204, 210, 58, hill);
    cv_rrect(30, 156, 28, 20, 2, house, hill);
    for (i = 0; i < 12; i++) {
        int32_t w = 4 + i * 28 / 12;
        cv_rect(44 - w / 2, 144 + i, w, 1, house);
    }
    cv_rect(52, 138, 5, 12, house);
    {
        uint16_t wc = (burst && ((be / 90) & 1)) ? accent : window;
        cv_rect(38, 162, 10, 10, wc);
        cv_rect(42, 162, 2, 10, house);
        cv_rect(38, 166, 10, 2, house);
        if (((t / 700u) % 5u) == 0u)
            cv_rect(38, 162, 10, 10, ww_mix565(window, hill, 80u));
    }
    {
        int32_t tx = 202 + (int32_t)ww_wave(t, 1200u, 1);
        cv_rect(tx - 2, 164, 4, 16, tree);
        ww_disc(tx, 160, 15, tree);
        ww_disc(tx, 151, 12, tree);
        ww_disc(tx, 143, 8, hill_lt);
    }

    /* beam from the saucer to the hill */
    if (keys || burst) {
        for (i = 0; i < 44; i++) {
            int32_t y2 = uy + 36 + i * 3;
            int32_t w = 12 + i * 3 + (burst ? 4 : 0);
            if (y2 >= 178)
                break;
            cv_rect(uc - w, y2, w * 2, 3, WW_BEAM);
            if (i < 30)
                cv_rect(uc - w / 2, y2, w, 3, WW_CYAN);
        }
        cv_rrect(uc - 36, 170, 72, 8, 4, ww_mix565(accent, hill, 70u), hill);
        cv_rrect(uc - 22, 172, 44, 4, 2, accent, ww_mix565(accent, hill, 70u));
    }

    /* saucer */
    cv_rrect(uc - 98, uy + 2, 196, 44, 22, WW_METAL_DK, space_mid);
    cv_rrect(uc - 94, uy, 188, 40, 20, WW_METAL, space_mid);
    cv_rrect(uc - 72, uy + 24, 144, 14, 7, WW_METAL_DK, WW_METAL);
    cv_rrect(uc - 70, uy + 7, 140, 5, 2, ww_mix565(WW_METAL, WW_WHITE, 120u), WW_METAL);
    ww_disc(uc, uy - 8, 36 + face * 3 / 255, WW_DOME);         /* dome */
    ww_disc(uc - 10, uy - 20, 12, WW_DOME_LT);
    {
        int32_t ew = (keys ? 11 : 9) + face * 4 / 255;
        ww_disc(uc - 15, uy, ew, WW_DARK);                     /* alien eyes */
        ww_disc(uc + 15, uy, ew, WW_DARK);
        ww_disc(uc - 12, uy - 3, 3, WW_WHITE);
        ww_disc(uc + 18, uy - 3, 3, WW_WHITE);
        if (keys || burst) {
            cv_rect(uc - 10, uy + 10, 20, 7, WW_DARK);
            cv_rect(uc - 5, uy + 15, 10, 2, accent2);
        } else if (face) {
            cv_rect(uc - 10, uy + 10, 20, 3 + face * 10 / 255, WW_DARK);
        } else {
            cv_rect(uc - 7, uy + 12, 14, 3, WW_DARK);
            cv_rect(uc - 9, uy + 10, 2, 2, WW_DARK);
            cv_rect(uc + 7, uy + 10, 2, 2, WW_DARK);
        }
    }
    cv_rect(uc - 2, uy - 46 - face * 8 / 255, 4, 18, WW_METAL);
    ww_disc(uc, uy - 48 - face * 8 / 255, 7, WW_RED);
    for (i = 0; i < 9; i++) {                          /* rim lights */
        uint16_t c;
        if (burst)
            c = (i & 1) ? accent2 : accent;
        else if (((ph + (uint32_t)i) % 4u) == 0u)
            c = i % 4 == 0 ? WW_RED : i % 4 == 1 ? yellow : i % 4 == 2 ? WW_GREEN : accent;
        else
            c = WW_METAL_DK;
        ww_disc(uc - 76 + i * 19, uy + 36, 5, c);
    }

    if (keys || burst) {                               /* notes riding the beam */
        for (i = 0; i < 4; i++) {
            uint32_t q = ((t / 60u) + (uint32_t)i * 6u) % 20u;
            int32_t ny = 172 - (int32_t)q * 6;
            int32_t nx = uc - 34 + i * 22;
            if (ny > uy + 44) {
                ww_disc(nx + 4, ny + 3, 4, WW_GOLD);
                cv_rect(nx + 7, ny - 11, 2, 14, WW_ORANGE);
            }
        }
    }
    if (burst) {
        uint32_t q = (uint32_t)be * 255u / 450u;
        int32_t rr = 46 + be * 22 / 450;
        ww_ring(uc, uy + 8, rr, 64, ww_mix565(accent, space_mid, q), 2);
        for (i = 0; i < 8; i++) {
            int32_t an = i * 11 + be / 18;
            int32_t sx = uc + (int32_t)ww_wave((uint32_t)an * 200u, 1000u, 36);
            int32_t sy = uy + 8 - be * 30 / 450 - (i & 1) * 7;
            ww_disc(sx, sy, 3, (i & 1) ? accent2 : yellow);
        }
    }
    ww_draw_flash_overlay();
    cv_blit(0, 0);
}

/* HOUSE: a cat by the window. A warm room at dusk, a lamp, a record player and a
 * city outside. The cat watches the town; notes light its windows, flick the
 * cat's ears and send a bright ring and sparkles across the room. */
static void ww_draw_cat(uint32_t t, int32_t bob, int32_t sway, uint8_t keys, uint8_t playing)
{
    static uint8_t prev_keys;
    static uint32_t burst_t0;
    uint16_t bg = WW_RGB(24, 20, 48);
    uint16_t bg2 = WW_RGB(36, 28, 64);
    uint16_t sky_top = WW_RGB(18, 22, 54);
    uint16_t sky_low = WW_RGB(58, 42, 88);
    uint16_t city = WW_RGB(30, 28, 62);
    uint16_t window = WW_RGB(255, 214, 140);
    uint16_t moon = WW_RGB(255, 238, 198);
    uint16_t cat = WW_RGB(255, 154, 78);
    uint16_t cat_dk = WW_RGB(190, 96, 44);
    uint16_t curtain = WW_RGB(198, 96, 132);
    uint16_t accent = WW_CYAN, accent2 = WW_PINK;
    int32_t i, y;
    int32_t cy = bob + (keys ? -2 : 0);
    int32_t burst = 0, be = 0;
    uint32_t since;

    if (keys && !prev_keys)
        burst_t0 = t;
    prev_keys = keys;
    since = t - burst_t0;
    if (since < 450u) {
        be = (int32_t)since;
        burst = 450 - be;
    }

    cv_begin(240, 194, bg);
    cv_rect(0, 160, 240, 34, bg2);                 /* floor */

    /* window frame and the dusk sky inside it */
    cv_rrect(92, 12, 144, 132, 8, WW_WOOD_DK, bg);
    for (y = 18; y < 138; y++) {
        uint16_t c = ww_mix565(sky_top, sky_low, (uint32_t)(y - 18) * 256u / 120u);
        cv_rect(100, y, 128, 1, c);
    }
    for (i = 0; i < 16; i++) {                     /* stars in the window */
        int32_t sx = 110 + (int32_t)((uint32_t)i * 37u % 108u);
        int32_t sy = 24 + (int32_t)((uint32_t)i * 29u % 62u);
        if (((t / 160u + (uint32_t)i * 5u) % 9u) == 0u)
            continue;
        cv_rect(sx, sy, 2, 2, (i % 4) == 0 ? window : moon);
    }
    {
        int32_t mx = 198, my = 40;
        uint16_t sky_m = ww_mix565(sky_top, sky_low, (uint32_t)(my - 18) * 256u / 120u);
        ww_disc(mx, my, 16, ww_mix565(sky_top, moon, 18u));
        ww_disc(mx, my, 12, ww_mix565(sky_top, moon, 36u));
        ww_disc(mx, my, 9, moon);
        ww_disc(mx + 4, my - 2, 8, sky_m);
    }
    for (i = 0; i < 8; i++) {                      /* town skyline */
        int32_t bw = 10 + (int32_t)((uint32_t)i * 37u % 6u);
        int32_t bx = 108 + i * 14;
        int32_t bh = 20 + (int32_t)((uint32_t)i * 17u % 30u);
        int32_t wy, wx;
        if (bx + bw > 220)
            continue;
        cv_rect(bx, 138 - bh, bw, bh, city);
        for (wy = 138 - bh + 4; wy < 134; wy += 6)
            for (wx = bx + 2; wx < bx + bw - 2; wx += 5)
                if (((wx * 7 + wy * 3 + i * 5) % 5) == 0) {
                    uint16_t wc = ((t / 800u + (uint32_t)(wx + wy)) % 7u == 0u) ?
                                  ww_mix565(city, window, 90u) : window;
                    if (burst && ((wx + wy + i) % 9) == 0)
                        wc = (i & 1) ? accent : accent2;
                    cv_rect(wx, wy, 2, 2, wc);
                }
    }
    cv_rect(163, 18, 3, 120, WW_WOOD_DK);          /* window mullions */
    cv_rect(100, 76, 128, 3, WW_WOOD_DK);
    cv_rect(100, 18, 128, 2, WW_WOOD);

    /* curtains and sill */
    cv_rect(92, 14, 16, 128, curtain);
    cv_rect(220, 14, 16, 128, curtain);
    for (i = 0; i < 3; i++) {
        cv_rect(96 + i * 4, 14, 2, 128, ww_dim565(curtain, 70u));
        cv_rect(224 + i * 4, 14, 2, 128, ww_dim565(curtain, 70u));
    }
    cv_rect(86, 10, 156, 3, WW_WOOD_DK);           /* curtain rod */
    ww_disc(86, 11, 4, WW_GOLD);
    ww_disc(236, 11, 4, WW_GOLD);
    cv_rect(84, 138, 156, 8, WW_WOOD_DK);          /* sill */
    cv_rect(84, 138, 156, 2, WW_WOOD);

    /* plant on the sill */
    cv_rrect(110, 128, 16, 10, 2, WW_ORANGE, WW_WOOD_DK);
    for (i = 0; i < 5; i++) {
        int32_t lx = 112 + i * 3;
        int32_t ly = 116 + (i & 1) * 4 + (int32_t)ww_wave(t + (uint32_t)i * 90u, 700u, 1);
        cv_line_t(118, 128, lx, ly, WW_GREEN, 2);
        ww_disc(lx, ly, 2, WW_GREEN);
    }

    /* hanging lamp and its warm cone */
    {
        int32_t lx = 42 + sway;
        cv_line_t(42, 0, lx, 30, WW_WOOD_DK, 2);
        for (i = 0; i < 14; i++) {                 /* shade */
            int32_t w = 8 + i * 24 / 14;
            cv_rect(lx - w / 2, 30 + i, w, 1, i < 4 ? WW_YELLOW : WW_GOLD);
        }
        for (y = 44; y < 160; y++) {               /* light cone */
            int32_t w = 14 + (y - 44) * 80 / 116;
            uint16_t c = ww_mix565(bg, window, 22u + (playing ? 6u : 0u) + (burst ? 18u : 0u));
            cv_rect(lx - w / 2, y, w, 1, c);
        }
        for (i = 0; i < 12; i++) {                 /* dust motes */
            int32_t q = (int32_t)((t / 160u + (uint32_t)i * 3u) % 9u);
            int32_t my = 60 + (int32_t)((uint32_t)i * 23u % 88u);
            int32_t mw = 14 + (my - 44) * 80 / 116;
            int32_t mx = lx - mw / 2 + 4 + (int32_t)((uint32_t)i * 19u % (uint32_t)(mw - 8));
            if (q < 7)
                ww_disc(mx, my, 1 + (i & 1), ww_mix565(window, bg, 80u));
        }
    }

    /* small table and record player on the left */
    cv_rect(8, 166, 4, 16, WW_WOOD_DK);
    cv_rect(88, 166, 4, 16, WW_WOOD_DK);
    cv_rect(4, 158, 92, 8, WW_WOOD_DK);
    cv_rect(4, 158, 92, 2, WW_WOOD);
    cv_rrect(16, 140, 72, 18, 5, WW_WOOD_DK, bg2);
    cv_rrect(20, 138, 64, 12, 4, WW_WOOD, WW_WOOD_DK);
    ww_disc(50, 144, 12, WW_DARK);
    ww_disc(50, 144, 9, WW_RGB(40, 40, 56));
    ww_disc(50, 144, 4, WW_GOLD);
    cv_line_t(76, 138, 60, 146, WW_METAL_DK, 2);
    if (playing) {
        int32_t s = (int32_t)((t / 90u) & 15u);
        int32_t rx = 50 + WW_C16[s] * 7 / 256;
        int32_t ry = 144 + WW_S16[s] * 7 / 256;
        ww_disc(rx, ry, 2, WW_YELLOW);
    }

    /* cat, seen from behind, sitting on the sill */
    {
        int32_t ear_lift = (keys || burst) ? 3 : 0;
        int32_t active = (keys || burst) ? 1 : 0;
        /* tail: one smooth tapered curve rooted behind the body; a travelling wave swishes the tip */
        {
            int32_t n = 24;
            for (i = 0; i < n; i++) {
                int32_t u = i * 100 / (n - 1), v = 100 - u;
                int32_t px = (v * v * v * 166 + 3 * v * v * u * 196 +
                              3 * v * u * u * 198 + u * u * u * 176) / 1000000;
                int32_t py = (v * v * v * (124 + cy) + 3 * v * v * u * (126 + cy) +
                              3 * v * u * u * (160 + cy) + u * u * u * (172 + cy)) / 1000000;
                int32_t wave = ww_wave(t + (uint32_t)u * 3u, 1200u, 100);
                int32_t amp = active ? 8 : 4;
                px += wave * amp * u * u / 1000000;
                py -= (active ? 7 : 2) * u * u / 10000;
                ww_disc(px, py, 6 - i * 3 / (n - 1), i >= n - 4 ? cat_dk : cat);
            }
        }
        for (i = 0; i < 14; i++) {                 /* ears */
            int32_t w = 12 - i * 10 / 14;
            int32_t yy = 82 - i - ear_lift + cy;
            cv_rect(144 - w / 2 + i / 4, yy, w, 1, cat);
            cv_rect(164 - w / 2 - i / 4, yy, w, 1, cat);
        }
        ww_disc(154, 116 + cy, 22, cat);           /* body */
        ww_disc(154, 88 + cy, 17, cat);            /* head */
        ww_disc(142, 136 + cy, 4, cat);            /* paws */
        ww_disc(166, 136 + cy, 4, cat);
    }

    /* a note: bright ring, sparkles and a few flying notes */
    if (burst) {
        uint32_t q = (uint32_t)be * 255u / 450u;
        int32_t rr = 20 + be * 22 / 450;
        ww_ring(154, 104, rr, 64, ww_mix565(accent, bg, q), 2);
        for (i = 0; i < 7; i++) {
            int32_t an = i * 11 + be / 18;
            int32_t sx = 154 + (int32_t)ww_wave((uint32_t)an * 200u, 1000u, 26);
            int32_t sy = 104 - be * 24 / 450 - (i & 1) * 6;
            ww_disc(sx, sy, 3, (i & 1) ? accent2 : WW_YELLOW);
        }
        for (i = 0; i < 3; i++) {                  /* notes rising from the window */
            int32_t ny = 100 - be * 20 / 450 - i * 10;
            int32_t nx = 186 + i * 8;
            ww_disc(nx + 3, ny + 2, 3, WW_GOLD);
            cv_rect(nx + 5, ny - 8, 2, 11, WW_ORANGE);
        }
    } else if (keys) {
        for (i = 0; i < 4; i++)
            ww_disc(170 + i * 7, 84 - i * 4, 2, (i & 1) ? accent2 : WW_YELLOW);
    }
    ww_draw_flash_overlay();
    cv_blit(0, 0);
}

/* ROCK: a dusk construction site. A friendly bulldozer pushes a dirt mound while a
 * little bird watches. ZING brightens the lamp, FIZZ adds exhaust, ECHO leaves
 * dust trails and SPACE opens the sky. A key press flashes a cyan ring and sends
 * dirt flying; the beacon and cab face react. */
static void ww_draw_dozer(uint32_t t, int32_t bob, int32_t sway, uint8_t keys, uint8_t playing)
{
    static uint8_t prev_keys;
    static uint32_t burst_t0;
    uint16_t sky_top = WW_RGB(14, 16, 40);
    uint16_t sky_mid = WW_RGB(44, 32, 78);
    uint16_t sky_low = WW_RGB(94, 52, 72);
    uint16_t city = WW_RGB(28, 24, 56);
    uint16_t window = WW_RGB(255, 214, 140);
    uint16_t moon = WW_RGB(255, 238, 198);
    uint16_t earth_dk = WW_RGB(48, 32, 26);
    uint16_t earth = WW_RGB(98, 62, 36);
    uint16_t earth_lt = WW_RGB(146, 96, 54);
    uint16_t track = WW_RGB(24, 26, 34);
    uint16_t steel = WW_RGB(150, 164, 186);
    uint16_t steel_dk = WW_RGB(80, 92, 116);
    uint16_t gold = WW_GOLD, yellow = WW_YELLOW;
    uint16_t accent = WW_CYAN, accent2 = WW_PINK;
    const ww_macro_t *mm = ww_lead_macros();
    int32_t mv[4], k, i, y;
    int32_t zing, fizz, echo, space;
    int32_t tx = 108 + sway;
    int32_t base = 146 + bob;                   /* top of the tracks */
    int32_t bx = tx + 78, by = base - 60 - (keys ? 6 : 0);
    int32_t scroll = (int32_t)(t / (keys ? 38u : (playing ? 55u : 88u)));
    uint32_t since, be = 0;
    int32_t burst = 0, hop = 0;
    uint16_t sky_m = ww_mix565(sky_top, sky_mid, 100u);
    uint16_t crane = ww_mix565(city, steel_dk, 90u);

    for (k = 0; k < 4; k++) {
        int32_t span = (int32_t)mm[k].hi - (int32_t)mm[k].lo;
        int32_t v = trk[WW_LEAD_TRK].p[mm[k].param];
        mv[k] = span > 0 ? ((v - mm[k].lo) * 255) / span : 128;
        if (mv[k] < 0) mv[k] = 0;
        if (mv[k] > 255) mv[k] = 255;
    }
    zing = mv[0]; fizz = mv[1]; echo = mv[2]; space = mv[3];

    if (keys && !prev_keys)
        burst_t0 = t;
    prev_keys = keys;
    since = t - burst_t0;
    if (since < 450u) {
        be = since;
        burst = (int32_t)(450u - since);
        if (be < 225u)
            hop = (int32_t)be * 8 / 225;
        else
            hop = (int32_t)(450u - be) * 8 / 225;
    }

    cv_begin(240, 194, sky_top);

    /* dusk sky: a cheap row gradient from deep indigo to warm horizon */
    for (y = 0; y < 142; y++) {
        uint16_t c = y < 78 ? ww_mix565(sky_top, sky_mid, (uint32_t)y * 256u / 78u)
                            : ww_mix565(sky_mid, sky_low, (uint32_t)(y - 78) * 256u / 64u);
        cv_rect(0, y, 240, 1, c);
    }

    /* stars, more of them when SPACE is open */
    for (i = 0; i < 12 + space * 18 / 255; i++) {
        int32_t sx = 6 + (int32_t)(((uint32_t)i * 53u + (uint32_t)(i * i) * 7u) % 228u);
        int32_t sy = 6 + (int32_t)(((uint32_t)i * 29u + (uint32_t)(i * i) * 3u) % 70u);
        int32_t tw = (int32_t)((t / 140u + (uint32_t)i * 5u) % 11u);
        uint16_t c = tw == 0 ? ww_mix565(sky_top, moon, 60u) : tw < 3 ? ww_mix565(sky_top, moon, 120u) : moon;
        if (tw == 0)
            continue;
        if ((i % 5) == 0) {
            cv_rect(sx - 1, sy, 3, 1, c);
            cv_rect(sx, sy - 1, 1, 3, c);
        } else
            cv_rect(sx, sy, 1, 1, c);
    }

    /* crescent moon with a soft two-step halo */
    {
        int32_t mx = 38, my = 28;
        ww_disc(mx, my, 22, ww_mix565(sky_top, moon, 18u));
        ww_disc(mx, my, 17, ww_mix565(sky_top, moon, 34u));
        ww_disc(mx, my, 12, moon);
        ww_disc(mx + 5, my - 3, 10, ww_mix565(sky_top, sky_mid, (uint32_t)my * 256u / 78u));
    }

    /* distant town and a crane silhouette on the horizon */
    for (i = 0; i < 10; i++) {
        int32_t bw = 12 + (int32_t)((uint32_t)i * 37u % 8u);
        int32_t bx2 = 6 + i * 19 + (int32_t)((uint32_t)i * 11u % 5u);
        int32_t bh = 24 + (int32_t)((uint32_t)i * 17u % 26u);
        int32_t wy, wx;
        if (bx2 + bw > 236)
            continue;
        cv_rect(bx2, 142 - bh, bw, bh, city);
        for (wy = 142 - bh + 4; wy < 138; wy += 6)
            for (wx = bx2 + 3; wx < bx2 + bw - 2; wx += 6)
                if (((wx * 7 + wy * 3 + i * 5) % 5) == 0) {
                    uint16_t wc = ((t / 900u + (uint32_t)(wx + wy)) % 7u == 0u) ?
                                  ww_mix565(city, window, 90u) : window;
                    if (burst && ((wx + wy + i) % 9) == 0)
                        wc = accent;
                    cv_rect(wx, wy, 3, 3, wc);
                }
    }
    cv_rect(206, 64, 3, 78, crane);             /* crane mast */
    cv_rect(176, 64, 62, 3, crane);             /* jib */
    cv_rect(184, 67, 1, 30, crane);             /* cable */
    cv_rect(183, 96, 4, 4, window);             /* hook light */
    cv_rect(202, 60, 10, 4, crane);             /* cab */
    cv_rect(232, 66, 2, 2, WW_RED);             /* tip light */

    /* earth: a second row gradient, then rocks and the mound */
    for (y = 142; y < 194; y++) {
        uint16_t c;
        if (y < 150)
            c = ww_mix565(earth_dk, earth, (uint32_t)(y - 142) * 200u / 8u);
        else if (y < 180)
            c = ww_mix565(earth, earth_dk, 70u);
        else
            c = ww_mix565(earth, earth_dk, 120u + (uint32_t)(y - 180) * 130u / 14u);
        cv_rect(0, y, 240, 1, c);
    }
    for (i = 0; i < 20; i++) {
        int32_t rx = 6 + (int32_t)((uint32_t)i * 61u % 228u);
        int32_t ry = 152 + (int32_t)((uint32_t)i * 23u % 36u);
        ww_disc(rx, ry, 1 + (i % 4), (i % 4) == 0 ? earth_lt : earth_dk);
    }
    for (i = 0; i < 60; i++) {                  /* mound the blade is pushing */
        int32_t w = 10 + (i * i) / 8;
        uint16_t c = i < 10 ? earth_lt : i < 40 ? earth : ww_mix565(earth, earth_dk, (uint32_t)(i - 40) * 12u);
        if (w > 86) w = 86;
        cv_rect(214 - w / 2, 122 + i, w, 1, c);
        if (i > 5 && i < 56)
            cv_rect(214 - w / 2, 122 + i, 4, 1, ww_mix565(earth, earth_dk, 90u));
    }
    ww_disc(198, 160, 4, earth_dk);
    ww_disc(230, 154, 4, earth_lt);
    ww_disc(212, 176, 3, earth_dk);
    ww_disc(186, 150, 3, earth_dk);

    /* ECHO: dust trails behind the machine */
    if (echo > 20) {
        int32_t n = 1 + echo * 2 / 255;
        for (i = 0; i < n; i++)
            cv_rect(tx - 96 - i * 8, base - 12 - i * 8, 18, 2, ww_mix565(earth, earth_lt, 100u));
    }

    /* dust behind the tracks */
    if (playing || keys) {
        int32_t n = 2 + fizz * 6 / 255;
        for (i = 0; i < n; i++) {
            int32_t q = (int32_t)((t / 70u + (uint32_t)i * 4u) % 13u);
            int32_t sx = tx - 88 - q * 6;
            int32_t sy = base + 6 - q * 3;
            int32_t r = 8 - q / 2;
            if (r > 0)
                ww_disc(sx, sy, r, q < 7 ? earth : earth_dk);
        }
    }

    /* tracks, wheels and rolling treads */
    cv_rrect(tx - 85, base + 24, 170, 6, 3, earth_dk, earth_dk);       /* ground shadow */
    cv_rrect(tx - 85, base, 170, 26, 12, track, earth_dk);
    cv_rrect(tx - 79, base + 4, 158, 18, 8, steel_dk, track);
    for (i = 0; i < 4; i++) {
        int32_t wx = tx - 62 + i * 42;
        ww_disc(wx, base + 13, 7, track);
        ww_disc(wx, base + 13, 4, steel_dk);
        ww_disc(wx, base + 13, 2, steel);
    }
    for (i = 0; i < 10; i++) {
        int32_t x = tx - 79 + (int32_t)(((uint32_t)scroll * 9u + (uint32_t)i * 16u) % 158u);
        cv_rect(x, base + 3, 7, 3, steel_dk);
        cv_rect(x, base + 20, 7, 3, steel_dk);
    }

    /* exhaust stack and smoke (FIZZ controls how much) */
    cv_rect(tx - 66, base - 90, 11, 5, steel);
    cv_rect(tx - 64, base - 86, 7, 32, steel_dk);
    for (i = 0; i < 1 + fizz * 5 / 255 + (playing ? 2 : 0); i++) {
        int32_t q = (int32_t)((t / 80u + (uint32_t)i * 5u) % 10u);
        int32_t r = 6 - q / 2;
        if (r > 0)
            ww_disc(tx - 60 - q * 3, base - 92 - q * 6, r,
                    q < 4 ? steel : ww_mix565(steel, sky_low, 110u));
    }

    /* body: dark silhouette rim, warm metal inside, a little hood highlight */
    cv_rrect(tx - 76, base - 56, 126, 52, 10, track, sky_m);
    cv_rrect(tx - 73, base - 52, 120, 46, 8, gold, track);
    cv_rect(tx - 68, base - 49, 44, 7, yellow);
    cv_rect(tx - 68, base - 38, 108, 3, ww_dim565(gold, 70u));
    for (i = 0; i < 5; i++)                     /* grille slots */
        cv_rect(tx - 60 + i * 8, base - 29, 5, 9, ww_dim565(gold, 110u));
    cv_rect(tx + 30, base - 44, 8, 20, ww_mix565(gold, WW_ORANGE, 90u));

    /* cab: dark rim, warm window, friendly face */
    cv_rrect(tx - 32, base - 98, 64, 48, 9, track, sky_m);
    cv_rrect(tx - 29, base - 95, 58, 42, 7, gold, track);
    cv_rrect(tx - 22, base - 90, 42, 25, 5, window, gold);
    {
        int32_t ex1 = tx - 8, ex2 = tx + 6, ey = base - 78;
        int32_t blink = !keys && ((t / 1300u) % 5u == 0u);
        if (blink) {
            cv_rect(ex1 - 3, ey, 6, 2, track);
            cv_rect(ex2 - 3, ey, 6, 2, track);
        } else {
            int32_t er = keys ? 4 : 3;
            ww_disc(ex1, ey, er, track);
            ww_disc(ex2, ey, er, track);
            cv_rect(ex1 - 1, ey - 2, 2, 2, WW_WHITE);
            cv_rect(ex2 - 1, ey - 2, 2, 2, WW_WHITE);
        }
        if (keys || burst) {
            cv_rect(tx - 3, base - 72, 6, 4, track);
            cv_rect(tx - 2, base - 68, 4, 2, accent2);
        } else {
            cv_rect(tx - 4, base - 72, 8, 2, track);
            cv_rect(tx - 6, base - 74, 2, 2, track);
            cv_rect(tx + 4, base - 74, 2, 2, track);
        }
    }

    /* beacon: amber pulse, cyan flash on a note */
    {
        int32_t bc_y = base - 106;
        uint16_t bc = burst ? accent : (((t / 250u) & 1u) ? WW_ORANGE : WW_RED);
        ww_disc(tx + 13, bc_y, 11, ww_mix565(sky_low, bc, 50u));
        ww_disc(tx + 13, bc_y, 7, ww_mix565(sky_low, bc, 130u));
        cv_rect(tx + 10, bc_y + 4, 6, 6, steel_dk);
        ww_disc(tx + 13, bc_y, 5, bc);
        ww_disc(tx + 13, bc_y, 2, WW_WHITE);
    }

    /* headlight glow (ZING brightens it) */
    {
        int32_t hx = tx + 44, hy = base - 42;
        uint16_t lamp = ww_mix565(window, WW_WHITE, (uint32_t)zing);
        ww_disc(hx, hy, 12, ww_mix565(gold, lamp, 50u));
        ww_disc(hx, hy, 8, ww_mix565(gold, lamp, 140u));
        ww_disc(hx, hy, 5, lamp);
        ww_disc(hx, hy, 2, WW_WHITE);
    }

    /* blade and arms */
    cv_rect(tx + 44, by + 18, bx - (tx + 44), 6, steel_dk);
    cv_rect(tx + 44, by + 44, bx - (tx + 44), 6, steel_dk);
    cv_rrect(bx - 2, by - 2, 28, 74, 8, track, earth);
    cv_rrect(bx, by, 24, 70, 6, steel, track);
    cv_rect(bx + 3, by + 5, 18, 5, WW_WHITE);
    cv_rect(bx + 3, by + 62, 18, 5, steel_dk);
    for (i = 0; i < 3; i++)                     /* dirt curling off the blade */
        ww_disc(bx + 18 + i * 4, by + 66 - i * 3, 3 + (i & 1), i & 1 ? earth_lt : earth);

    /* little bird on the mound */
    {
        int32_t birdx = 214, birdy = 117 - hop + (int32_t)ww_wave(t, 900u, 2);
        cv_rect(birdx - 10, birdy - 2, 7, 4, window);       /* tail */
        ww_disc(birdx, birdy, 5, window);                   /* body */
        cv_rect(birdx - 3, birdy - 2, 4, 3, ww_mix565(window, earth, 80u));  /* wing */
        ww_disc(birdx + 6, birdy - 4, 4, window);           /* head */
        cv_rect(birdx + 10, birdy - 4, 3, 3, WW_ORANGE);    /* beak */
        cv_rect(birdx + 6, birdy - 6, 2, 2, track);         /* eye */
        if (burst) {
            cv_line_t(birdx - 4, birdy - 3, birdx - 9, birdy - 8, window, 2);
            cv_line_t(birdx + 1, birdy - 4, birdx + 1, birdy - 11, window, 2);
        }
    }

    /* traffic cone in the left foreground */
    cv_rect(14, 186, 20, 4, track);
    for (y = 170; y < 186; y++) {
        int32_t w = 4 + (y - 170) * 8 / 16;
        cv_rect(24 - w / 2, y, w, 1, WW_ORANGE);
        if (y >= 176 && y <= 179)
            cv_rect(24 - w / 2 + 1, y, w - 2, 1, window);
    }

    /* a note: expanding cyan ring, sparks, flying dirt */
    if (burst) {
        uint32_t q = be * 255u / 450u;
        int32_t rr = 12 + (int32_t)(be * 36u / 450u);
        ww_ring(bx + 12, by + 36, rr, 64, ww_mix565(accent, earth, q), 2);
        for (i = 0; i < 8; i++) {
            int32_t an = i * 11 + (int32_t)(be / 18u);
            int32_t sx = bx + 12 + (int32_t)(ww_wave((uint32_t)an * 200u, 1000u, 30));
            int32_t sy = by + 36 - (int32_t)(be * 34u / 450u) - (i & 1) * 7;
            ww_disc(sx, sy, 3, (i & 1) ? accent2 : yellow);
        }
        for (i = 0; i < 5; i++)
            ww_disc(bx + 14 + i * 5, by + 70 - (int32_t)(be * 16u / 450u) - i * 3, 3, earth_lt);
    } else if (keys) {
        for (i = 0; i < 4; i++)
            ww_disc(bx + 14 + i * 7, by + 66 - i * 3, 3, (i & 1) ? accent2 : yellow);
    }
    ww_draw_flash_overlay();
    cv_blit(0, 0);
}

/* full-screen takeover while a knob turns. Drawn straight on the panel
 * (lcd_fill), so it may take the whole 240x240. */
/* the character reacts to a knob turn, contained to its region */
static void ww_draw_react(uint8_t kind, uint32_t e, int16_t val)
{
    static const int8_t DX[8] = {1,0,-1,0, 1,-1,-1,1};
    static const int8_t DY[8] = {0,1,0,-1, 1,1,-1,-1};
    int32_t i, cx = 120, cy = 97;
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
    uint32_t k, csig, ksig;
    static uint32_t ww_csig = 0xFFFFFFFFu, ww_ksig = 0xFFFFFFFFu;
    static uint8_t ww_drawn, ww_last_pack = 0xFF, ww_last_preset = 0xFF;
    uint32_t beat, ph;
    int32_t bob = 0;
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

    /* pack or lead changed: flash the small labels, then get out of the way */
    if (ww_pack != ww_last_pack || trk[WW_LEAD_TRK].preset != ww_last_preset || ww_last_pack == 0xFF) {
        ww_last_pack = ww_pack;
        ww_last_preset = (uint8_t)trk[WW_LEAD_TRK].preset;
        ww_flash_t0 = fm1_ms;
        ww_flash_on = 1;
        ww_csig = 0xFFFFFFFFu;
        ww_ksig = 0xFFFFFFFFu;
    }
    if (ww_flash_on && fm1_ms - ww_flash_t0 >= 1500u) {
        ww_flash_on = 0;
        ww_csig = 0xFFFFFFFFu;
    }
    if (!ww_drawn || ui.force) {
        lcd_fill(0, 0, 240, 240, T_BG);
        ww_drawn = 1;
        ww_csig = 0xFFFFFFFFu;
        ww_ksig = 0xFFFFFFFFu;
    }

    /* the compact knob strip: macros, knob highlight and the turn wobble */
    {
        const ww_macro_t *m = ww_lead_macros();
        ksig = (uint32_t)ww_pack * 7u + (uint32_t)ww_last_k;
        for (k = 0; k < 4u; k++)
            ksig = ksig * 131u + (uint16_t)trk[WW_LEAD_TRK].p[m[k].param];
        if (ww_wob_k < 4u)
            ksig ^= ((uint32_t)(fm1_ms / 33u) * 7u);   /* ~30 fps while turning */
        if (ksig != ww_ksig) {
            ww_ksig = ksig;
            ww_draw_knobs(ww_wob_k < 4u ? ww_wave(fm1_ms, 90u, 5) : 0);
        }
    }

    /* the scene bobs on the beat; the pack alone decides which world is shown */
    beat = song.g[G_BPM] > 0 ? 60000u / (uint32_t)song.g[G_BPM] : 500u;
    ph = beat ? fm1_ms % beat : 0u;
    if (song.playing) {
        if (ph < beat / 10u)
            bob = -6;
        else if (ph < beat / 5u)
            bob = -3;
    }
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
        int32_t keys = fm1_in.notes != 0;
        int32_t sway = 0;
        if (song.playing && beat)
            sway = (ph < beat / 2u) ? -3 : 3;       /* side-to-side sway */
        if (keys)                       /* a key is down: a little hop */
            bob -= 4;
        if (ww_anim_on) {               /* every knob turn gets a quick hop */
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
        /* smooth animation: redraw ~30 fps with time in the signature */
        csig = 0x80000000u ^ ((uint32_t)(fm1_ms / 33u) * 7u) ^
               ((uint32_t)ww_pack << 12) ^ (keys ? 2u : 0u) ^ (song.playing ? 1u : 0u);
        if (csig != ww_csig) {
            ww_csig = csig;
            if (ww_pack == 0)
                ww_draw_ufo(fm1_ms, bob, sway, (uint8_t)keys, (uint8_t)song.playing);
            else if (ww_pack == 1)
                ww_draw_cat(fm1_ms, bob, sway, (uint8_t)keys, (uint8_t)song.playing);
            else if (ww_pack == 2)
                ww_draw_guitar(fm1_ms, bob, sway, (uint8_t)keys, (uint8_t)song.playing);
            else
                ww_draw_dozer(fm1_ms, bob, sway, (uint8_t)keys, (uint8_t)song.playing);
        }
    }
    if (ww_anim_on) {                       /* the character reacts to the knob turn */
        uint32_t e = fm1_ms - ww_anim_t0;
        if (e < WW_REACT_MS) {
            ww_draw_react(ww_anim_kind, e, ww_anim_val);
        } else {
            ww_anim_on = 0;
            ww_csig = 0xFFFFFFFFu;          /* scene redraw, cleared */
            ww_ksig = 0xFFFFFFFFu;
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

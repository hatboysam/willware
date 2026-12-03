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
/* each pack: name, tempo, its own genre-appropriate lead voices (ANALOG preset
 * indices) and which of them is the default. Leads cycle only within the pack. */
#define WW_LEADS_MAX 4
typedef struct {
    const char *name;
    uint8_t bpm;
    uint8_t nleads;
    uint8_t leads[WW_LEADS_MAX];
    uint8_t def;
} ww_packdef_t;
static const ww_packdef_t ww_packs[] = {
    { "TECHNO", 128, 4, { 0 /*SAW LEAD*/, 4 /*ACID*/, 6 /*RAVE*/, 8 /*PLUCK*/ }, 0 },
    { "HOUSE",  122, 4, { 0 /*SAW LEAD*/, 5 /*SINE KEY*/, 3 /*PWM STR*/, 8 /*PLUCK*/ }, 0 },
    { "SAMBA",  100, 4, { 8 /*PLUCK*/, 5 /*SINE KEY*/, 11 /*STRINGS*/, 9 /*BRASS*/ }, 0 },
};
#define WW_NPACK ((uint8_t)(sizeof ww_packs / sizeof ww_packs[0]))
static uint8_t ww_pack;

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

/* pack 0: "Techno" in A minor, 128 BPM. drums/bass/chords loop; lead live + scale-locked.
 * Drums: 4-on-floor kick, clap 2&4, offbeat open hats, quiet 16th closed hats.
 * Bass: offbeat acid 8ths (ACID preset, mono, resonance). Chords: short Am stabs.
 * Lead: SAW LEAD, unison + detune + drive + sends, so it cuts through. */
static void ww_apply_pack(uint8_t pack)
{
    track_t *d, *b, *c, *l;
    ww_pack = (uint8_t)(pack % WW_NPACK);

    for (uint32_t i = 0; i < NTRK; i++) {
        ww_clear_steps(&trk[i]);
        ww_common(&trk[i]);
    }

    /* T1 drums (lanes: 0 KICK 1 SNARE 2 CLAP 3 HAT 4 OPENHAT 5 TOM 6 RIM 7 BELL) */
    d = &trk[0];
    ww_sound(d, ENGI_DRUM, 0);
    d->p[P_LEVEL] = 112;
    d->p[P_LN0] = 127;              /* kick: loudest */
    d->p[P_LN1] = 90;
    d->p[P_LN2] = 100;              /* clap */
    d->p[P_LN3] = 52;               /* closed hat: quiet 16ths */
    d->p[P_LN4] = 88;               /* open hat: offbeat */
    d->p[P_LN5] = 90;
    d->p[P_LN6] = 70;
    d->p[P_LN7] = 90;
    /* per-pack groove: drums, bass, chords */
    b = &trk[1];
    c = &trk[2];
    if (ww_pack == 0) {             /* TECHNO: 4-floor, offbeat acid bass, beat stabs */
        ww_hits(d, 0, 0x1);  ww_hits(d, 4, 0x1);  ww_hits(d, 8, 0x1);  ww_hits(d, 12, 0x1);
        ww_hits(d, 4, 0x5);  ww_hits(d, 12, 0x5);
        ww_hits(d, 2, 0x10); ww_hits(d, 6, 0x10); ww_hits(d, 10, 0x10); ww_hits(d, 14, 0x10);
        ww_hits(d, 1, 0x8);  ww_hits(d, 3, 0x8);  ww_hits(d, 5, 0x8);  ww_hits(d, 7, 0x8);
        ww_hits(d, 9, 0x8);  ww_hits(d, 11, 0x8); ww_hits(d, 13, 0x8); ww_hits(d, 15, 0x8);
        ww_sound(b, 0, 4 /* ACID */);
        b->p[P_LEVEL] = 104; b->p[P_E4] = 68; b->p[P_E5] = 100; b->p[P_E6] = 28; b->p[P_GLIDE] = 8;
        ww_note1(b, 2, 45); ww_note1(b, 6, 45); ww_note1(b, 10, 45); ww_note1(b, 14, 57);
        ww_sound(c, 0, 3 /* PWM STR */);
        c->p[P_LEVEL] = 72; c->p[P_SGATE] = 38;
        ww_chord(c, 4, 57, 60, 64); ww_chord(c, 12, 57, 60, 64);
    } else if (ww_pack == 1) {      /* HOUSE: bass on beats, offbeat chord stabs */
        ww_hits(d, 0, 0x1);  ww_hits(d, 4, 0x1);  ww_hits(d, 8, 0x1);  ww_hits(d, 12, 0x1);
        ww_hits(d, 4, 0x5);  ww_hits(d, 12, 0x5);
        ww_hits(d, 2, 0x10); ww_hits(d, 6, 0x10); ww_hits(d, 10, 0x10); ww_hits(d, 14, 0x10);
        ww_hits(d, 1, 0x8);  ww_hits(d, 3, 0x8);  ww_hits(d, 5, 0x8);  ww_hits(d, 7, 0x8);
        ww_hits(d, 9, 0x8);  ww_hits(d, 11, 0x8); ww_hits(d, 13, 0x8); ww_hits(d, 15, 0x8);
        ww_sound(b, 0, 2 /* SQR BASS */);
        b->p[P_LEVEL] = 102; b->p[P_E4] = 58; b->p[P_E5] = 40;
        ww_note1(b, 0, 45); ww_note1(b, 4, 45); ww_note1(b, 8, 48); ww_note1(b, 12, 43);
        ww_sound(c, 0, 3 /* PWM STR */);
        c->p[P_LEVEL] = 76; c->p[P_SGATE] = 34;
        ww_chord(c, 2, 57, 60, 64); ww_chord(c, 6, 57, 60, 64);
        ww_chord(c, 10, 57, 60, 64); ww_chord(c, 14, 57, 60, 64);
    } else {                        /* SAMBA: acoustic percussion + plucked chords, no synths */
        d->p[P_LN0] = 120; d->p[P_LN2] = 0; d->p[P_LN3] = 60;
        d->p[P_LN4] = 40;  d->p[P_LN5] = 95; d->p[P_LN6] = 90;
        ww_hits(d, 0, 0x1);  ww_hits(d, 8, 0x1);                       /* kick 1 & 3 */
        ww_hits(d, 3, 0x40); ww_hits(d, 6, 0x40); ww_hits(d, 11, 0x40); /* rim syncopation */
        ww_hits(d, 2, 0x8);  ww_hits(d, 5, 0x8);  ww_hits(d, 9, 0x8);
        ww_hits(d, 13, 0x8); ww_hits(d, 15, 0x8);
        ww_hits(d, 4, 0x20); ww_hits(d, 12, 0x20);                     /* toms */
        ww_sound(b, 0, 5 /* SINE KEY */);                              /* mellow upright bass */
        b->p[P_LEVEL] = 100; b->p[P_E4] = 70; b->p[P_E5] = 10;
        ww_note1(b, 0, 45); ww_note1(b, 4, 48); ww_note1(b, 8, 45); ww_note1(b, 12, 43);
        ww_sound(c, 0, 8 /* PLUCK */);                                 /* nylon-guitar feel */
        c->p[P_LEVEL] = 78; c->p[P_SGATE] = 70;
        ww_chord(c, 2, 57, 60, 64); ww_chord(c, 6, 57, 60, 64);
        ww_chord(c, 10, 57, 60, 64); ww_chord(c, 14, 57, 60, 64);
    }

    /* T4 lead: live, scale-locked, voice from the pack's own genre list */
    l = &trk[3];
    {
        const ww_packdef_t *pd = &ww_packs[ww_pack];
        ww_sound(l, 0, pd->leads[pd->def % pd->nleads]);
    }
    l->p[P_LEVEL] = 118;
    if (ww_pack != 2) {             /* electronic: fat unison saw */
        l->p[P_VOICE] = V_UNISON; l->p[P_DETUNE] = 34;
        l->p[P_E4] = 108; l->p[P_E5] = 22; l->p[P_E6] = 18;
        l->p[P_CHOR] = 45; l->p[P_DLY] = 40; l->p[P_REV] = 26; l->p[P_GLIDE] = 6;
    } else {                        /* acoustic: clean and airy */
        l->p[P_VOICE] = V_POLY; l->p[P_DETUNE] = 0;
        l->p[P_E4] = 96; l->p[P_E5] = 12; l->p[P_E6] = 0;
        l->p[P_CHOR] = 18; l->p[P_DLY] = 22; l->p[P_REV] = 42; l->p[P_GLIDE] = 0;
    }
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

static const uint16_t ww_macro_param[4] = { P_E4, P_E5, P_DLY, P_REV };
static const char *const ww_macro_name[4] = { "BRIGHT", "WOBBLE", "ECHO", "SPACE" };
static const int16_t ww_macro_lo[4] = { 30, 0, 0, 0 };
static const int16_t ww_macro_hi[4] = { 120, 110, 90, 80 };

static int ww_ui_on(void) { return ww_mode; }

static void ww_ui_macro(uint32_t k, int32_t s)
{
    int16_t *vp = &trk[WW_LEAD_TRK].p[ww_macro_param[k]];
    int32_t v = *vp + s * 3;
    if (v < ww_macro_lo[k])
        v = ww_macro_lo[k];
    if (v > ww_macro_hi[k])
        v = ww_macro_hi[k];
    *vp = (int16_t)v;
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
    apply_preset_to(t, pd->leads[cur]);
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
}

/* the animated buddy: bobs and mouths on the beat, blinks, sleeps when stopped.
 * Drawn into its own region only, so the static chrome is never repainted. */
static void ww_draw_char(int32_t bob, int32_t sway, int32_t arm, int32_t mouth, int32_t eyeh,
                         int32_t dot, uint8_t playing)
{
    int32_t i;
    cv_begin(160, 100, T_BG);
    /* four beat dots (light up in sequence while playing) */
    for (i = 0; i < 4; i++)
        cv_rect(50 + i * 16, 92, 8, 6, (playing && i == dot) ? T_ACCENT : T_DIM);
    /* arms (raise on the beat) */
    cv_rect(18, 42 + arm + bob, 12, 18, T_THEME);
    cv_rect(130, 42 + arm + bob, 12, 18, T_THEME);
    /* body (sways side to side) */
    cv_rrect(30 + sway, 8 + bob, 100, 76, 26, T_THEME, T_BG);
    cv_rect(78 + sway, 2 + bob, 4, 8, T_ACCENT);            /* antenna */
    cv_rect(62 + sway, 36 + bob, 10, eyeh, T_INK);          /* eyes */
    cv_rect(88 + sway, 36 + bob, 10, eyeh, T_INK);
    cv_rect(70 + sway, 66 + bob, 20, mouth, T_INK);         /* mouth */
    cv_blit(40, 34);
}

/* static chrome: title, transport shape, pack/lead chips, macro bars */
static void ww_draw_static(void)
{
    uint32_t k;
    lcd_fill(0, 0, 240, 240, T_BG);

    cv_begin(240, 28, T_BG);
    cv_text(8, 3, &AF_M, "WILLWARE", T_TEXT);
    if (song.playing) {
        cv_rect(206, 6, 8, 16, T_ACCENT);
        cv_rect(218, 6, 8, 16, T_ACCENT);
    } else {
        cv_line_t(206, 4, 206, 24, T_ACCENT, 3);
        cv_line_t(206, 4, 223, 14, T_ACCENT, 3);
        cv_line_t(206, 24, 223, 14, T_ACCENT, 3);
    }
    cv_blit(0, 0);

    /* pack + lead chips: two separate canvases (the pattern the first pass used) */
    cv_begin(108, 34, T_BG);
    cv_rrect(0, 0, 108, 34, 8, T_SURF, T_BG);
    cv_text(8, 4, &AF_S, "PACK", T_MID);
    cv_text(8, 16, &AF_S, ww_packs[ww_pack].name, T_TEXT);
    cv_blit(8, 140);
    cv_begin(108, 34, T_BG);
    cv_rrect(0, 0, 108, 34, 8, T_TINT, T_BG);
    cv_frame(1, 1, 106, 32, T_ACCENT);
    cv_text(8, 4, &AF_S, "LEAD", T_MID);
    {
        const engine_t *le = ENGINES[eng_idx(trk[WW_LEAD_TRK].eng_req)];
        const char *ln = le->npresets ? le->presets[trk[WW_LEAD_TRK].preset % le->npresets].name : "---";
        cv_text(8, 16, &AF_S, ln, T_TEXT);
    }
    cv_blit(124, 140);

    /* four macro bars */
    cv_begin(240, 50, T_BG);
    for (k = 0; k < 4u; k++) {
        int32_t v = trk[WW_LEAD_TRK].p[ww_macro_param[k]];
        int32_t lo = ww_macro_lo[k], hi = ww_macro_hi[k], h = 28, fill;
        int32_t x = (int32_t)k * 60 + 8;
        uint16_t col = k == 0 ? T_THEME : k == 1 ? T_ACCENT : k == 2 ? T_KEY : T_SEL;
        if (v < lo)
            v = lo;
        if (v > hi)
            v = hi;
        fill = (v - lo) * h / (hi - lo);
        cv_text(x, 0, &AF_S, ww_macro_name[k], T_MID);
        cv_rrect(x, 14, 44, h + 6, 6, T_RAISE, T_BG);
        if (fill > 0)
            cv_rect(x + 4, 17 + (h - fill), 36, fill, col);
    }
    cv_blit(0, 182);
}

static int ww_ui_draw(void)
{
    uint32_t k, sig, csig;
    static uint32_t ww_sig = 0xFFFFFFFFu, ww_csig = 0xFFFFFFFFu;
    uint32_t beat, ph;
    int32_t bob = 0, mouth = 3, blink;
    if (!ww_mode)
        return 0;
    song.sel = WW_LEAD_TRK;                 /* keys always play the lead */

    /* static chrome: redraw only when the visible state changes */
    sig = song.playing ? 1u : 0u;
    sig = sig * 131u + (uint32_t)ww_pack;
    sig = sig * 131u + (uint16_t)trk[WW_LEAD_TRK].preset;
    for (k = 0; k < 4u; k++)
        sig = sig * 131u + (uint16_t)trk[WW_LEAD_TRK].p[ww_macro_param[k]];
    if (ui.force || sig != ww_sig) {
        ww_sig = sig;
        ww_csig = 0xFFFFFFFFu;          /* force the character with it */
        ww_draw_static();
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
    {
        int32_t eyeh = blink ? 3 : 16, keys = fm1_in.notes != 0;
        int32_t sway = 0, arm = 0, dot = 0;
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
        csig = (uint32_t)(bob + 20) * 10000u + (uint32_t)(sway + 4) * 1000u +
               (uint32_t)(arm + 8) * 100u + (uint32_t)mouth * 10u + (uint32_t)eyeh + (uint32_t)dot * 500u +
               (keys ? 1000000u : 0u) + (song.playing ? 2000000u : 0u);
        if (csig != ww_csig) {
            ww_csig = csig;
            ww_draw_char(bob, sway, arm, mouth, eyeh, dot, (uint8_t)song.playing);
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

/* ROCKET PETRI: the cultures. Each voice's oscillators can be replaced by a living sound source that grows on its
 * own while the note sounds (the idea of FEETAUDIO's Petri: ten "cultures" in petri dishes, and CRISIS, cultures
 * crossed). Here each culture is a small model of something alive, its state driving the waveform:
 *   MOSS      reaction-diffusion (Gray-Scott, 32 cells) read as a wavetable, sprayed like grains
 *   SPORE     a cellular automaton (64 cells, rules 30 90 110 ...) whose generations are the waveforms
 *   INDIGO    FM whose ratio and index wander (Brownian walks)
 *   BLOOM     predator and prey (Lotka-Volterra) folding a sine
 *   PETAL     additive: 10 partials whose energy diffuses along the spectrum
 *   PHYSARUM  six detuned saws pulled into step (Kuramoto coupling): they drift apart and lock
 *   PHAGE     formants (vowels) moved by an epidemic (S I R, immunity waning: waves of infection)
 *   MYCELIUM  two Karplus-Strong strings feeding each other, plucked again now and then
 *   DIATOM    struck shells (six modes, bar -> bell -> plate), a rain of strikes while held
 *   LUX       a sine fed back into its own phase, the feedback ruled by the logistic map (chaos)
 * GROW is how fast the culture lives, FORM its shape, MUTATE its accidents. CRISIS: a second culture beside the
 * first, CROSS from one to the other and, past 60 %, the two multiplied. Integer arithmetic, as the rest of ABYSS.
 * (Included in abyss_dsp.c, after the helpers.) */

enum { CU_OFF, CU_MOSS, CU_SPORE, CU_INDIGO, CU_BLOOM, CU_PETAL, CU_PHYS, CU_PHAGE, CU_MYCEL, CU_DIATOM, CU_LUX, CU_COUNT };

#define CU_KS 1024u                       /* a string's longest period, samples (43 Hz) */
typedef struct {
    uint32_t ph[6];                       /* phases */
    int32_t a[32], b[32];                 /* MOSS u, v; PETAL amplitudes */
    int16_t tab[64], old[64];             /* the waveform now and the one it crossfades from */
    uint32_t xf, xinc;                    /* crossfade 0..65535 and its step a sample */
    uint32_t ca0, ca1;                    /* SPORE: the row */
    int32_t x, y, z, w;                   /* BLOOM x y; PHAGE S I R; LUX x; INDIGO ratio, index */
    int32_t f1l, f1b, f2l, f2b;           /* PHAGE: two formant filters */
    int32_t ml[6], mb[6], mf[6], mr;      /* DIATOM: modes (state, frequency Q30) and decay Q30 */
    int32_t yprev, lp;                    /* LUX: the last output; MYCELIUM: its strings' damping filters */
    int32_t lp2;
    uint32_t kw, kp1, kp2;                /* MYCELIUM: write place, periods Q8 */
    uint32_t cnt, gen;
    int32_t norm;                         /* a level that follows the culture's own loudness, Q8 */
    uint8_t trig, seeded, kind;
} cu_t;
static cu_t cu_st[AB_NV][2];
static int16_t cu_ks[AB_NV][2][2][CU_KS] AB_POOL;
static int32_t cu_buf[2][AB_BLOCK];
static uint8_t cu_trig_seen[AB_NV];

static uint32_t cu_rng = 0x2545F491u;
static inline uint32_t cu_rand(void) { uint32_t x = cu_rng; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return cu_rng = x; }
static inline int32_t cu_rs(void) { return (int32_t)cu_rand() >> 16; }      /* -32768..32767 */
static inline int32_t cu_sin(uint32_t ph)
{
    uint32_t i = ph >> 22, fr = (ph >> 6) & 0xFFFFu;
    int32_t a = AB_SINE[i], b = AB_SINE[i + 1u];
    return a + (((b - a) * (int32_t)fr) >> 16);
}
static inline int32_t cu_tab(const int16_t *t, uint32_t ph)
{
    uint32_t i = ph >> 26, fr = (ph >> 10) & 0xFFFFu;
    int32_t a = t[i], b = t[(i + 1u) & 63u];
    return a + (((b - a) * (int32_t)fr) >> 16);
}
/* the waveform being crossfaded into the new one */
static inline int32_t cu_wave(cu_t *s, uint32_t ph)
{
    int32_t n = cu_tab(s->tab, ph);
    if (s->xf < 65535u) {
        int32_t o = cu_tab(s->old, ph);
        n = o + (((n - o) * (int32_t)(s->xf >> 1)) >> 15);
        s->xf = s->xf + s->xinc > 65535u ? 65535u : s->xf + s->xinc;
    }
    return n;
}
static void cu_newtab(cu_t *s, const int32_t *v, uint32_t blocks)   /* v: 64 values, any scale: centred, normalised */
{
    int32_t mean = 0, pk = 1, i;
    for (i = 0; i < 64; i++) mean += v[i];
    mean >>= 6;
    for (i = 0; i < 64; i++) { int32_t d = v[i] - mean; if (d < 0) d = -d; if (d > pk) pk = d; }
    for (i = 0; i < 64; i++) s->old[i] = (int16_t)cu_wave(s, (uint32_t)i << 26);
    for (i = 0; i < 64; i++) s->tab[i] = (int16_t)ab_clamp((int32_t)(((int64_t)(v[i] - mean) * 30000) / pk), -32767, 32767);
    s->xf = 0;
    s->xinc = 65535u / (blocks * AB_BLOCK + 1u) + 1u;
}

/* ---- MOSS: Gray-Scott on 32 cells, Q14; F and k from FORM (spots .. stripes .. chaos) */
static void moss_step(cu_t *s, int32_t form)
{
    int32_t F = 410 + form * 6, K = 1000 + form * 2, i;   /* F 0.025..0.062, k 0.061..0.073 (x16384) */
    int32_t nu[32], nv[32];
    for (i = 0; i < 32; i++) {
        int32_t u = s->a[i], v = s->b[i], l = (i + 31) & 31, r = (i + 1) & 31;
        int32_t lu = s->a[l] + s->a[r] - 2 * u, lv = s->b[l] + s->b[r] - 2 * v;
        int32_t uvv = (((u * v) >> 14) * v) >> 14;
        nu[i] = ab_clamp(u + (lu >> 2) - uvv + ((F * (16384 - u)) >> 14), 0, 16384);
        nv[i] = ab_clamp(v + (lv >> 3) + uvv - (((F + K) * v) >> 14), 0, 16384);
    }
    for (i = 0; i < 32; i++) { s->a[i] = nu[i]; s->b[i] = nv[i]; }
}
static void moss_seed(cu_t *s)
{
    int32_t i;
    for (i = 0; i < 32; i++) { s->a[i] = 16384; s->b[i] = 0; }
    for (i = 0; i < 3; i++) { uint32_t c = cu_rand() & 31u; s->a[c] = 8192; s->b[c] = 8192; s->b[(c + 1) & 31] = 6000; }
}
static void cu_moss(cu_t *s, uint32_t inc, int32_t grow, int32_t form, int32_t mut, int32_t *o, uint32_t n)
{
    uint32_t i, steps;
    int32_t v[64], sum = 0;
    if (!s->seeded) { moss_seed(s); s->seeded = 1; }
    s->cnt += (uint32_t)(grow * grow) + 40u;     /* steps a block: 0.004 .. 1 */
    steps = s->cnt / 10040u;
    s->cnt %= 10040u;
    if (steps) {
        for (i = 0; i < steps * 4u; i++) moss_step(s, form);
        for (i = 0; i < 32u; i++) sum += s->b[i];
        if (sum < 600 || (mut && (int32_t)(cu_rand() % 4000u) < mut)) {   /* died out, or a spore lands */
            uint32_t c = cu_rand() & 31u;
            s->a[c] = 8192; s->b[c] = 8192;
        }
        for (i = 0; i < 64u; i++) {
            uint32_t c = i >> 1;
            v[i] = (i & 1u) ? (s->b[c] + s->b[(c + 1) & 31]) / 2 - s->a[c] / 4 : s->b[c] - s->a[c] / 4;
        }
        cu_newtab(s, v, 4u);
    }
    for (i = 0; i < n; i++) {                    /* grains: the read place sprayed by MUTATE */
        uint32_t jit = mut ? (uint32_t)((cu_rs() * mut) >> 3) << 6 : 0u;
        o[i] = cu_wave(s, s->ph[0] + jit);
        s->ph[0] += inc;
    }
}

/* ---- SPORE: an elementary cellular automaton, its row the waveform */
static void cu_spore(cu_t *s, uint32_t inc, int32_t grow, int32_t form, int32_t mut, int32_t *o, uint32_t n)
{
    static const uint8_t RULE[8] = {30, 90, 110, 150, 45, 105, 73, 57};
    uint32_t i, per = 2u + (uint32_t)((100 - grow) * (100 - grow)) / 40u;
    if (!s->seeded || (!s->ca0 && !s->ca1) || (s->ca0 == 0xFFFFFFFFu && s->ca1 == 0xFFFFFFFFu)) {
        s->ca0 = cu_rand(); s->ca1 = 0x00010000u | (cu_rand() & 0x0F0F0F0Fu); s->seeded = 1;
    }
    if (++s->cnt >= per) {
        uint32_t r = RULE[ab_clamp(form * 8 / 101, 0, 7)], n0 = 0, n1 = 0, b;
        int32_t v[64];
        s->cnt = 0;
        for (b = 0; b < 64u; b++) {
            uint32_t l = (b + 63u) & 63u, rr = (b + 1u) & 63u;
#define CB(k) ((k) < 32u ? (s->ca0 >> (k)) & 1u : (s->ca1 >> ((k) - 32u)) & 1u)
            uint32_t idx = CB(l) << 2 | CB(b) << 1 | CB(rr), bit = (r >> idx) & 1u;
            if (b < 32u) n0 |= bit << b; else n1 |= bit << (b - 32u);
        }
        if (mut && (int32_t)(cu_rand() % 100u) < mut) { uint32_t k = cu_rand() & 63u; if (k < 32u) n0 ^= 1u << k; else n1 ^= 1u << (k - 32u); }
        s->ca0 = n0; s->ca1 = n1;
        for (b = 0; b < 64u; b++)
            v[b] = (int32_t)(CB((b + 63u) & 63u) + 2u * CB(b) + CB((b + 1u) & 63u));
#undef CB
        cu_newtab(s, v, per);
    }
    for (i = 0; i < n; i++) { o[i] = cu_wave(s, s->ph[0]); s->ph[0] += inc; }
}

/* ---- INDIGO: Brownian FM: ratio around FORM's, index from MUTATE, both walking at GROW's speed */
static void cu_indigo(cu_t *s, uint32_t inc, int32_t grow, int32_t form, int32_t mut, int32_t *o, uint32_t n)
{
    int32_t rc = 128 + form * 896 / 100, ic = 64 + mut * 12;   /* ratio Q8 0.5..4; index Q8 0.25..5 */
    uint32_t i, minc, bk;
    if (!s->seeded) { s->x = rc; s->w = ic; s->seeded = 1; }
    s->x += (cu_rs() * grow) >> 15;   s->x += (rc - s->x) >> 5;
    s->w += (cu_rs() * grow) >> 14;   s->w += (ic - s->w) >> 4;
    s->x = ab_clamp(s->x, 32, 1400); s->w = ab_clamp(s->w, 0, 2400);
    minc = (uint32_t)(((uint64_t)inc * (uint32_t)s->x) >> 8);
    bk = (uint32_t)s->w * 10430u;                /* index Q8 x sine Q8 -> phase (683565275 / 2^16 a unit) */
    for (i = 0; i < n; i++) {
        int32_t m = cu_sin(s->ph[1]) >> 7;       /* Q8 */
        o[i] = cu_sin(s->ph[0] + (uint32_t)m * bk);
        s->ph[0] += inc; s->ph[1] += minc;
    }
}

/* ---- BLOOM: Lotka-Volterra (Q12); prey folds the sine, predator bends the pitch */
static void cu_bloom(cu_t *s, uint32_t inc, int32_t grow, int32_t form, int32_t mut, int32_t *o, uint32_t n)
{
    uint32_t i, pinc;
    int32_t dt = 2 + grow * grow / 40, g;
    if (!s->seeded || s->x <= 40 || s->y <= 40 || s->x > 20000 || s->y > 20000) { s->x = 6144; s->y = 4096; s->seeded = 1; }
    {
        int32_t dx = (s->x * (4096 - s->y)) >> 12, dy = (s->y * (s->x - 4096)) >> 12;
        s->x += (dx * dt) >> 10; s->y += (dy * dt) >> 10;
    }
    g = 256 + ((form * 16 * (s->x >> 4)) >> 8);       /* fold gain Q8: 1 .. ~10 */
    pinc = (uint32_t)(((uint64_t)inc * (uint32_t)(65536 + ((s->y - 4096) * mut >> 6))) >> 16);
    for (i = 0; i < n; i++) {
        int32_t v = (cu_sin(s->ph[0]) * g) >> 8;       /* +-32768 x gain, folded back */
        v += 32768;
        v &= 131071;
        if (v > 65536) v = 131072 - v;
        o[i] = v - 32768;
        s->ph[0] += pinc;
    }
}

/* ---- PETAL: 10 partials; energy diffuses between neighbours, drawn to FORM's spectrum, MUTATE kicks */
static void cu_petal(cu_t *s, uint32_t inc, int32_t grow, int32_t form, int32_t mut, int32_t *o, uint32_t n)
{
    uint32_t i, k, top = 10u;
    int32_t sum = 0, d = grow * 40, br = 1 + form / 8;
    if (!s->seeded) { for (k = 0; k < 10u; k++) s->a[k] = 16384 / (int32_t)(k + 1u); s->seeded = 1; }
    {
        int32_t na[10];
        for (k = 0; k < 10u; k++) {
            int32_t l = k ? s->a[k - 1] : s->a[k], r = k < 9u ? s->a[k + 1] : 0, t = 16384 * br / ((int32_t)k + br);
            na[k] = s->a[k] + (((l + r - 2 * s->a[k]) * d) >> 14) + ((t - s->a[k]) >> 7);
        }
        if (mut && (int32_t)(cu_rand() % 200u) < mut) na[cu_rand() % 10u] += 9000;
        for (k = 0; k < 10u; k++) { s->a[k] = ab_clamp(na[k], 0, 24000); sum += s->a[k]; }
    }
    while (top && (uint64_t)inc * top > 0x70000000u) top--;   /* none above ~19 kHz */
    s->norm = sum > 16384 ? (int32_t)(16384u * 256u / (uint32_t)sum) : 256;
    for (i = 0; i < n; i++) {
        int32_t acc = 0;
        for (k = 0; k < top; k++) acc += (cu_sin(s->ph[0] * (k + 1u)) * s->a[k]) >> 14;
        o[i] = (acc * s->norm) >> 8;
        s->ph[0] += inc;
    }
}

/* ---- PHYSARUM: six saws, detuned by MUTATE, coupled by FORM (Kuramoto: each pulled towards the mean phase); GROW
 * breathes the coupling so they drift apart and lock again */
static void cu_phys(cu_t *s, uint32_t inc, int32_t grow, int32_t form, int32_t mut, int32_t *o, uint32_t n)
{
    static const int8_t DET[6] = {-5, -3, -1, 1, 3, 5};
    uint32_t i, k, w[6];
    int32_t kp, br;
    if (!s->seeded) { for (k = 0; k < 6u; k++) s->ph[k] = cu_rand(); s->seeded = 1; }
    s->gen += (uint32_t)grow * 2200u;                   /* the breath: 0 .. ~1 Hz */
    br = grow ? 16384 + (cu_sin(s->gen) >> 1) : 32767;  /* Q15 0.5..1 */
    for (k = 0; k < 6u; k++)                            /* MUTATE: up to +-3 % (+-50 cents) */
        w[k] = inc + (uint32_t)((int32_t)(inc >> 12) * DET[k] * mut / 4);
    kp = (int32_t)(((uint64_t)inc * (uint32_t)form * (uint32_t)br) / (100u * 32768u * 5u));   /* the pull a 4 samples */
    for (i = 0; i < n; i++) {
        int32_t acc = 0;
        if (!(i & 3u)) {
            int32_t sx = 0, sy = 0;
            for (k = 0; k < 6u; k++) { sx += cu_sin(s->ph[k] + 0x40000000u); sy += cu_sin(s->ph[k]); }
            sx /= 6; sy /= 6;
            for (k = 0; k < 6u; k++) {
                int32_t rs = ((sy >> 1) * (cu_sin(s->ph[k] + 0x40000000u) >> 1) - (sx >> 1) * (cu_sin(s->ph[k]) >> 1)) >> 13;
                s->ph[k] += (uint32_t)(int32_t)(((int64_t)rs * kp) >> 15);
            }
        }
        for (k = 0; k < 6u; k++) {
            acc += ab_osc(W_SAW, s->ph[k], w[k], (w[k] >> 15) | 1u, 0);
            s->ph[k] += w[k];
        }
        o[i] = acc / 4;
    }
}

/* ---- PHAGE: a saw through two formants; the vowel follows the infected share of an S I R epidemic whose immunity
 * wanes (so it comes back in waves); FORM is how contagious it is */
static void cu_phage(cu_t *s, uint32_t inc, int32_t grow, int32_t form, int32_t mut, int32_t *o, uint32_t n)
{
    static const uint16_t F1[5] = {800, 400, 300, 450, 330}, F2[5] = {1150, 2000, 2300, 800, 900};   /* A E I O U */
    int32_t beta = 300 + form * 12, gam = 260, wane = 30, dt = 1 + grow * grow / 300, pos, f1, f2, q = 2600;
    uint32_t i, vi, vf;
    if (!s->seeded) { s->x = 16000; s->y = 300; s->z = 0; s->seeded = 1; }
    {
        int32_t S = s->x, I = s->y, R = s->z, inf = (((S * I) >> 14) * beta) >> 10, rec = (I * gam) >> 10, wn = (R * wane) >> 10;
        S += ((-inf + wn) * dt) >> 4; I += ((inf - rec) * dt) >> 4; R += ((rec - wn) * dt) >> 4;
        if (I < 40) I = 40;
        s->x = ab_clamp(S, 0, 16384); s->y = ab_clamp(I, 0, 16384); s->z = ab_clamp(R, 0, 16384);
    }
    pos = ab_clamp((s->y * 4 * 256) / 6000 + ((cu_rs() * mut) >> 12), 0, 4 * 256 - 1);   /* 0 .. 4 vowels, Q8 */
    vi = (uint32_t)pos >> 8; vf = (uint32_t)pos & 255u;
    f1 = F1[vi] + (((int32_t)F1[vi + (vi < 4u)] - F1[vi]) * (int32_t)vf >> 8);
    f2 = F2[vi] + (((int32_t)F2[vi + (vi < 4u)] - F2[vi]) * (int32_t)vf >> 8);
    f1 = f1 * 2334 / 1000; f2 = f2 * 2334 / 1000;        /* 2 pi f / FS, Q14 */
    for (i = 0; i < n; i++) {
        int32_t x = ab_osc(W_SAW, s->ph[0], inc, (inc >> 15) | 1u, 0) >> 1, h;
        s->ph[0] += inc;
        s->f1l += (f1 * s->f1b) >> 14; h = x - s->f1l - ((q * s->f1b) >> 14); s->f1b += (f1 * h) >> 14;
        s->f2l += (f2 * s->f2b) >> 14; h = x - s->f2l - ((q * s->f2b) >> 14); s->f2b += (f2 * h) >> 14;
        s->f1b = ab_clamp(s->f1b, -200000, 200000); s->f2b = ab_clamp(s->f2b, -200000, 200000);
        s->f1l = ab_clamp(s->f1l, -200000, 200000); s->f2l = ab_clamp(s->f2l, -200000, 200000);
        o[i] = ab_clamp((s->f1b + (s->f2b * 3 >> 2)) >> 1, -40000, 40000);
    }
}

/* ---- MYCELIUM: two plucked strings feeding each other (the second at FORM's interval), plucked again at random
 * while held (MUTATE), ringing as long as GROW lets them */
static void ks_pluck(int16_t *b, uint32_t w, uint32_t len, int32_t bright)
{
    uint32_t j;
    int32_t lp = 0;
    for (j = 0; j < len && j < CU_KS; j++) {
        int32_t r = cu_rs();
        lp += ((r - lp) * bright) >> 7;
        b[(w - j) & (CU_KS - 1u)] = (int16_t)ab_clamp(b[(w - j) & (CU_KS - 1u)] + lp, -32767, 32767);
    }
}
static inline int32_t ks_read(const int16_t *b, uint32_t w, uint32_t p8)
{
    uint32_t ip = p8 >> 8, fr = p8 & 255u;
    int32_t a = b[(w - ip) & (CU_KS - 1u)], c = b[(w - ip - 1u) & (CU_KS - 1u)];
    return a + (((c - a) * (int32_t)fr) >> 8);
}
static void cu_mycel(cu_t *s, int16_t (*ks)[CU_KS], uint32_t inc, uint32_t trig, uint32_t gate, int32_t grow, int32_t form,
                     int32_t mut, int32_t *o, uint32_t n)
{
    static const uint16_t RAT[5] = {256, 171, 128, 192, 205};    /* unison, 5th, octave, 4th, 3rd (period, Q8) */
    uint32_t i, p = (inc >> 8) ? 0xFFFFFFFFu / (inc >> 8) : CU_KS * 256u;   /* period Q8 */
    int32_t g = 32300 + grow * 46 / 10, bright = 30 + mut;               /* loss a pass: 0.986 .. 0.9998 */
    if (p > (CU_KS - 2u) * 256u) p = (CU_KS - 2u) * 256u;
    if (p < 512u) p = 512u;
    s->kp1 = p;
    s->kp2 = ab_clamp((int32_t)((p * RAT[ab_clamp(form * 5 / 101, 0, 4)]) >> 8), 512, (CU_KS - 2) * 256);
    if (trig) ks_pluck(ks[0], s->kw, p >> 8, bright + 40);
    if (gate && mut && (cu_rand() % 3000u) < (uint32_t)mut) ks_pluck(ks[(cu_rand() >> 7) & 1u], s->kw, p >> 9, bright);
    for (i = 0; i < n; i++) {
        int32_t y1 = ks_read(ks[0], s->kw, s->kp1), y2 = ks_read(ks[1], s->kw, s->kp2), n1, n2;
        s->lp += (y1 - s->lp) >> 1; s->lp2 += (y2 - s->lp2) >> 1;
        n1 = (s->lp * g) >> 15; n2 = (s->lp2 * g) >> 15;
        n1 += (y2 - n1) >> 6;  n2 += (y1 - n2) >> 4;                  /* the hyphae: each into the other */
        s->kw++;
        ks[0][s->kw & (CU_KS - 1u)] = (int16_t)ab_clamp(n1, -32767, 32767);
        ks[1][s->kw & (CU_KS - 1u)] = (int16_t)ab_clamp(n2, -32767, 32767);
        o[i] = (y1 + y2) * 3 / 4;
    }
}

/* ---- DIATOM: six modes (coupled-form oscillators, Q30 frequency, Q28 state), bar -> bell -> plate with FORM;
 * GROW the ring, MUTATE a rain of strikes while held */
static void cu_diatom(cu_t *s, uint32_t inc, uint32_t trig, uint32_t gate, int32_t grow, int32_t form, int32_t mut, int32_t *o,
                      uint32_t n)
{
    static const uint16_t SH[3][6] = {{100, 276, 540, 893, 1334, 1864},   /* bar */
                                      {100, 200, 240, 300, 420, 540},     /* bell */
                                      {100, 159, 214, 230, 265, 292}};    /* plate */
    uint32_t i, k, f = (uint32_t)ab_clamp(form, 0, 99) * 2u, a = f / 100u, fr = f % 100u;
    int32_t t60 = 80 << (grow / 15), strike = trig;
    if (gate && mut && (cu_rand() % 1600u) < (uint32_t)mut) strike = 2;
    for (k = 0; k < 6u; k++) {
        uint32_t ratio = (SH[a][k] * (100u - fr) + SH[a + 1u][k] * fr) / 100u;   /* x100 */
        uint64_t ik = (uint64_t)inc * ratio / 100u;
        /* 2 sin(pi f / FS), Q30: low modes as 2 pi f / FS (exact enough, finer), high ones from the sine; none past FS / 8 */
        s->mf[k] = ik > 0x1FFFFFFFu ? 0 : ik < 0x08000000u ? (int32_t)((ik * 1686629713u) >> 30)
                                                           : (int32_t)cu_sin((uint32_t)(ik >> 1)) << 16;
        if (strike && s->mf[k]) {
            int32_t amp = (1 << 27) / (int32_t)(k + 1u);
            if (strike == 2) amp = (amp >> 2) + (int32_t)((cu_rand() >> 6) & ((1u << 25) - 1u));
            s->mb[k] += amp;
        }
    }
    s->mr = (int32_t)(1073741824 - (int32_t)(168000000 / (uint32_t)t60));  /* the decay a sample, Q30 */
    for (i = 0; i < n; i++) {
        int32_t acc = 0;
        for (k = 0; k < 6u; k++) {
            if (!s->mf[k]) continue;
            s->ml[k] += (int32_t)(((int64_t)s->mf[k] * s->mb[k]) >> 30);
            s->mb[k] -= (int32_t)(((int64_t)s->mf[k] * s->ml[k]) >> 30);
            s->mb[k] = (int32_t)(((int64_t)s->mb[k] * s->mr) >> 30);
            s->ml[k] = (int32_t)(((int64_t)s->ml[k] * s->mr) >> 30);
            acc += s->ml[k] >> 13;
        }
        o[i] = ab_clamp(acc, -45000, 45000);
    }
}

/* ---- LUX: y = sin(phase + beta y), beta from FORM, stirred by the logistic map (r from GROW) as MUTATE says */
static void cu_lux(cu_t *s, uint32_t inc, int32_t grow, int32_t form, int32_t mut, int32_t *o, uint32_t n)
{
    int32_t r = 57344 + grow * 82, beta;               /* r Q14: 3.5 .. 4.0 */
    uint32_t i, bk;
    if (!s->seeded || s->x <= 0 || s->x >= 16384) { s->x = 5000 + (int32_t)(cu_rand() & 4095u); s->seeded = 1; }
    s->x = (int32_t)(((int64_t)r * s->x >> 14) * (16384 - s->x) >> 14);
    beta = form * 5 * (16384 - mut * 120 + ((mut * 120 * s->x) >> 14)) >> 14;   /* rad Q8: up to ~2 */
    bk = (uint32_t)ab_clamp(beta, 0, 1000) * 10430u;
    for (i = 0; i < n; i++) {
        int32_t y = cu_sin(s->ph[0] + (uint32_t)((s->yprev >> 7)) * bk);
        s->yprev = (y + s->yprev) >> 1;
        o[i] = y;
        s->ph[0] += inc;
    }
}

/* one culture's block into o */
static void cu_run(uint32_t v, uint32_t slot, uint32_t kind, uint32_t inc, uint32_t trig, uint32_t gate, int32_t grow,
                   int32_t form, int32_t mut, int32_t *o, uint32_t n)
{
    cu_t *s = &cu_st[v][slot];
    if (s->kind != kind) {                       /* a new culture in this dish: a clean one */
        uint32_t j;
        int16_t *b = &cu_ks[v][slot][0][0];
        for (j = 0; j < 2u * CU_KS; j++) b[j] = 0;
        for (j = 0; j < sizeof *s; j++) ((uint8_t *)s)[j] = 0;
        s->kind = (uint8_t)kind;
        s->xf = 65535u;
    }
    grow = ab_clamp(grow, 0, 100); form = ab_clamp(form, 0, 100); mut = ab_clamp(mut, 0, 100);
    switch (kind) {
    case CU_MOSS: cu_moss(s, inc, grow, form, mut, o, n); break;
    case CU_SPORE: cu_spore(s, inc, grow, form, mut, o, n); break;
    case CU_INDIGO: cu_indigo(s, inc, grow, form, mut, o, n); break;
    case CU_BLOOM: cu_bloom(s, inc, grow, form, mut, o, n); break;
    case CU_PETAL: cu_petal(s, inc, grow, form, mut, o, n); break;
    case CU_PHYS: cu_phys(s, inc, grow, form, mut, o, n); break;
    case CU_PHAGE: cu_phage(s, inc, grow, form, mut, o, n); break;
    case CU_MYCEL: cu_mycel(s, cu_ks[v][slot], inc, trig, gate, grow, form, mut, o, n); break;
    case CU_DIATOM: cu_diatom(s, inc, trig, gate, grow, form, mut, o, n); break;
    default: cu_lux(s, inc, grow, form, mut, o, n); break;
    }
    {                                            /* the cultures made about as loud as each other (Q8) */
        static const uint16_t G[CU_COUNT] = {256, 256, 560, 256, 210, 300, 256, 400, 420, 230, 256};
        uint32_t i, g = G[kind < CU_COUNT ? kind : 0];
        if (g != 256u)
            for (i = 0; i < n; i++) o[i] = ab_clamp((o[i] * (int32_t)g) >> 8, -45000, 45000);
    }
}

/* the voice's source this block: one culture, or CRISIS (two, crossed) */
static void cu_voice(uint32_t v, uint32_t c1, uint32_t c2, int32_t cross, uint32_t inc, uint32_t trig, uint32_t gate, int32_t grow,
                     int32_t form, int32_t mut, int32_t *out, uint32_t n)
{
    uint32_t i;
    cu_run(v, 0, c1, inc, trig, gate, grow, form, mut, cu_buf[0], n);
    if (!c2) {
        for (i = 0; i < n; i++) out[i] = cu_buf[0][i];
        return;
    }
    cu_run(v, 1, c2, inc, trig, gate, grow, 100 - form, mut, cu_buf[1], n);   /* (the second: FORM mirrored) */
    {
        int32_t fade = ab_clamp(cross, 0, 60) * 32767 / 60, ring = cross > 60 ? (cross - 60) * 32767 / 40 : 0;
        for (i = 0; i < n; i++) {
            int32_t a = cu_buf[0][i], b = cu_buf[1][i], x = a + (((b - a) * fade) >> 15);
            if (ring) {
                int32_t m = ((a >> 1) * (b >> 1)) >> 13;
                x += ((m - x) * ring) >> 15;
            }
            out[i] = x;
        }
    }
}

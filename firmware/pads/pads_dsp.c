/* ROCKET PADS: the engine. A pocket sampler for the FM-1 in the manner of the phone sampler apps: 64 pads in four
 * banks of 16, each a sample (IMA ADPCM in blocks of 256, from the flash or from RAM) with its own pitch, volume,
 * pan, filter, start and end, attack and release, ONE SHOT / GATE / LOOP, reverse and choke group; twelve voices;
 * a sequencer of 16 patterns (up to 4 bars at 96 ticks a beat, recorded live, quantised or not, swing, a chain);
 * 16 mix effects on the whole mix; resampling of the output into a new pad; a metronome. Integer arithmetic.
 * Portable: the host test includes this file with its own sample memory. */
#include <stdint.h>

#ifndef AB_BLOCK
#define AB_BLOCK 32u
#endif
#ifndef PD_OUT
#define PD_OUT(pkt) ((void)0)                 /* (a MIDI packet out to the phone; the firmware sends it on USB) */
#endif
#define PD_N 64u                          /* pads: 4 banks x 16 */
#define PD_VOICES 12u
#define SM_BLK 256u                       /* samples an ADPCM block */
#define SM_BLKB 132u                      /* its bytes: predictor (2), index (1), 0, 128 bytes of nibbles */
#define PT_N 16u                          /* patterns */
#define PT_EV 96u                         /* events a pattern */
#define TPB 96u                           /* ticks a beat */
#define TP16 24u                          /* ticks a 16th */

static inline int32_t pd_clamp(int32_t x, int32_t lo, int32_t hi) { return x < lo ? lo : x > hi ? hi : x; }

/* ---------------------------------------------------------------- parameters --- */
enum { M_ONESHOT, M_GATE, M_LOOP, M_COUNT };
typedef struct {                          /* one pad's sound (16 bytes: the store keeps them as they are) */
    int8_t pitch, fine;                   /* semitones -24..24, cents -50..50 */
    uint8_t vol, pan;                     /* 0..100, 0..100 (50 the middle) */
    uint16_t start, end;                  /* where it plays, per mille of the sample */
    uint8_t atk, rel;                     /* 0..100 (ms-ish curve) */
    uint8_t mode, rev, choke, cut;        /* M_*, 0/1, group 0..4, filter 0..100 (100 open) */
    uint8_t rsv[2];
} pad_t;

enum { FX_CRUSH, FX_PITCH, FX_COMB, FX_RING, FX_REVERB, FX_STUTTER, FX_GATE, FX_HIPASS, FX_LOPASS, FX_CUTTER,
       FX_REVERSE, FX_DUB, FX_TEMPO, FX_FLANGER, FX_DIRT, FX_COMP, FX_COUNT };
static const char *const FX_NAME[FX_COUNT] = {"CRUSH", "PITCH", "COMB", "RING", "REVERB", "STUTTER", "GATE", "HI PASS",
                                              "LO PASS", "CUTTER", "REVERSE", "DUB DLY", "TEMPO DLY", "FLANGER", "DIRT", "COMP"};
static const char *const FX_A[FX_COUNT] = {"BITS", "SHIFT", "FREQ", "FREQ", "SIZE", "LENGTH", "RATE", "CUTOFF", "CUTOFF",
                                           "CHANCE", "LENGTH", "TIME", "DIV", "RATE", "DRIVE", "AMOUNT"};
static const char *const FX_B[FX_COUNT] = {"RATE", "MIX", "FDBK", "MIX", "MIX", "MIX", "DEPTH", "RES", "RES",
                                           "DIV", "MIX", "FDBK", "FDBK", "DEPTH", "TONE", "MIX"};

typedef struct {                          /* the song's settings (saved with the pads) */
    uint8_t bpm, swing, quant, metro;     /* 60..220, 0..75 %, 0 OFF 1 1/16 2 1/8 3 1/16T 4 1/32, 0/1 */
    uint8_t scale, root, chain, keys;     /* keys mode: scale 0..8, transpose -12..12 (+12), chain 0/1, keys 0/1 */
    uint8_t fxa[FX_COUNT], fxb[FX_COUNT]; /* each effect's two values, 0..100 */
    uint16_t fxon;                        /* the effects on */
    uint8_t master_cut, rsv[5];
    /* LEAD: no oscillator of its own; three tuned resonators sing with the sound of the pads playing, on the notes of
     * an arp (or a held chord, or the keys) in the song's scale */
    uint8_t lmode, lrate, lring, lmix;    /* L_*, 0..4 (1/8 1/8T 1/16 1/16T 1/32), 0..100, 0..100 */
    uint8_t loct, ltone, lgate, lchord;   /* -2..2 (+2), 0..100, 5..100 %, 0..4 */
} song_t;
enum { L_OFF, L_UP, L_DOWN, L_UPDOWN, L_RANDOM, L_CHORD, L_DRONE, L_KEYS, L_COUNT };
static const char *const L_NAME[L_COUNT] = {"OFF", "UP", "DOWN", "UP DN", "RANDOM", "CHORD", "DRONE", "KEYS"};
static const char *const LCH_NAME[5] = {"TRIAD", "7TH", "SUS", "POWER", "SCALE"};
static const uint8_t SCALE_LEN[9] = {12, 7, 7, 7, 7, 7, 7, 5, 5};
static const uint8_t SCALE[9][12] = {{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}, {0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10},
                                     {0, 2, 3, 5, 7, 9, 10}, {0, 1, 3, 5, 7, 8, 10}, {0, 2, 4, 5, 7, 9, 10},
                                     {0, 2, 3, 5, 7, 8, 11}, {0, 2, 4, 7, 9}, {0, 3, 5, 7, 10}};

typedef struct { uint16_t tick, len; uint8_t pad, vel; } ev_t;
typedef struct { uint8_t n, bars, rsv[2]; ev_t e[PT_EV]; } pat_t;

static pad_t pd[PD_N];
static song_t sg;
static pat_t pt[PT_N];

/* the samples: where each pad's blocks are, how long, at what rate (the UI fills these from the flash table) */
static const uint8_t *sm_src[PD_N];
static uint32_t sm_len[PD_N];
static uint16_t sm_rate[PD_N];
enum { SF_ADPCM, SF_ULAW, SF_PCM16 };     /* the sound's form: ADPCM blocks (compact), 8-bit mu-law (cleaner), 16-bit (the phone) */
static uint8_t sm_fmt[PD_N];
static int16_t ulaw_dec(uint8_t u)
{
    int32_t t;
    u = (uint8_t)~u;
    t = (((int32_t)(u & 0x0F) << 3) + 0x84) << ((u & 0x70) >> 4);
    return (int16_t)(u & 0x80 ? 0x84 - t : t - 0x84);
}
static int16_t ULAW[256];
static uint8_t ulaw_enc(int32_t x)
{
    int32_t sign = 0, exp = 7, mant;
    uint32_t mask;
    if (x < 0) { x = -x; sign = 0x80; }
    if (x > 32635) x = 32635;
    x += 0x84;
    for (mask = 0x4000; !(x & (int32_t)mask) && exp > 0; mask >>= 1) exp--;
    mant = (x >> (exp + 3)) & 0x0F;
    return (uint8_t)~(sign | (exp << 4) | mant);
}

static const int16_t IMA_STEP[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55,
    60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544,
    598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660,
    4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500,
    20350, 22385, 24623, 27086, 29794, 32767};
static const int8_t IMA_ADJ[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

/* one block of 256 samples (b: its 132 bytes) into o */
static void adpcm_block(const uint8_t *b, int16_t *o)
{
    int32_t pred = (int16_t)(b[0] | b[1] << 8), idx = b[2] > 88 ? 88 : b[2], i;
    for (i = 0; i < (int32_t)SM_BLK; i++) {
        uint32_t code = (b[4 + (i >> 1)] >> ((i & 1) * 4)) & 15u;
        int32_t step = IMA_STEP[idx], diff = step >> 3;
        if (code & 4u) diff += step;
        if (code & 2u) diff += step >> 1;
        if (code & 1u) diff += step >> 2;
        pred = code & 8u ? pred - diff : pred + diff;
        pred = pd_clamp(pred, -32768, 32767);
        idx = pd_clamp(idx + IMA_ADJ[code & 7u], 0, 88);
        o[i] = (int16_t)pred;
    }
}
/* the encoder (resampling, the built-in kit): state carried block to block, each block's header its start state */
typedef struct { int32_t pred, idx; } ima_t;
static void adpcm_enc_block(ima_t *s, const int16_t *x, uint8_t *b)
{
    int32_t i;
    b[0] = (uint8_t)s->pred; b[1] = (uint8_t)(s->pred >> 8); b[2] = (uint8_t)s->idx; b[3] = 0;
    for (i = 0; i < 128; i++) b[4 + i] = 0;
    for (i = 0; i < (int32_t)SM_BLK; i++) {
        int32_t step = IMA_STEP[s->idx], d = x[i] - s->pred, code = 0, diff = step >> 3;
        if (d < 0) { code = 8; d = -d; }
        if (d >= step) { code |= 4; d -= step; diff += step; }
        if (d >= step >> 1) { code |= 2; d -= step >> 1; diff += step >> 1; }
        if (d >= step >> 2) { code |= 1; diff += step >> 2; }
        s->pred = pd_clamp(code & 8 ? s->pred - diff : s->pred + diff, -32768, 32767);
        s->idx = pd_clamp(s->idx + IMA_ADJ[code & 7], 0, 88);
        b[4 + (i >> 1)] |= (uint8_t)(code << ((i & 1) * 4));
    }
}

/* ---------------------------------------------------------------- voices --- */
typedef struct {
    int16_t c[SM_BLK];                    /* the block decoded */
    int32_t blk;                          /* which (-1 none) */
    uint32_t pos, inc;                    /* Q12 sample place, step */
    uint32_t s0, s1;                      /* its range, samples */
    int32_t env, ea, er;                  /* Q16 level, attack and release steps */
    int32_t gl, gr, lp[2], k;             /* pan gains Q15, filter state and coefficient Q15 */
    uint8_t pad, on, held, rel, rev, mode, choke, kill, fmt;
    uint32_t age, off_at;                 /* start order; the sequencer's release tick (0 none) */
} voice_t;
static voice_t vc[PD_VOICES];
static uint32_t vc_age;

static struct {
    volatile int16_t master;              /* Q15, the MASTER pot */
    volatile uint8_t quiet;               /* a fade around a flash erase */
    uint8_t note, gate, drone;            /* (the console's status line) */
    int32_t outg;
    volatile uint8_t playing, rec, rec_armed;
    volatile uint32_t tick;               /* the pattern's place, ticks */
    volatile uint32_t ticks_all;          /* ticks since PLAY (releases) */
    uint32_t tacc;                        /* Q16 ticks */
    volatile uint8_t pat, pat_next;
    volatile uint16_t hits;               /* pads hit since the UI looked (bit = pad in the bank shown) */
    volatile uint64_t hit64;
    uint32_t click;                       /* metronome: samples left, pitch */
    uint32_t click_ph, click_inc;
    int32_t mcut_lp[2], mcut_bp[2];       /* master DJ filter */
    volatile int32_t peak;
} pd_st;

static uint32_t pd_rand_s = 0x1234567u;
static inline uint32_t pd_rand(void) { uint32_t x = pd_rand_s; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return pd_rand_s = x; }

/* 2^(c/1200) in Q16 for c cents in -4800..4800: an octave table and a semitone fraction */
static uint32_t cents_q16(int32_t c)
{
    static const uint16_t SEMI[12] = {0, 3897, 8026, 12400, 17034, 21944, 27146, 32657, 38496, 44682, 51236, 58180};   /* (2^(s/12)-1) Q16 */
    int32_t oct = 0, s, f;
    uint32_t v;
    while (c < 0) { c += 1200; oct--; }
    oct += c / 1200; c %= 1200;
    s = c / 100; f = c % 100;
    v = 65536u + SEMI[s];
    v += (uint32_t)((((s < 11 ? 65536u + SEMI[s + 1] : 131072u) - v) * (uint32_t)f) / 100u);
    return oct >= 0 ? v << oct : v >> -oct;
}

static void voice_ms(voice_t *v, uint32_t ms_atk, uint32_t ms_rel)
{
    v->ea = ms_atk ? (int32_t)(65536u * 1000u / (ms_atk * (AB_FS / 1000u) + 1u)) : 65536;
    v->er = (int32_t)(65536u * 1000u / ((ms_rel + 2u) * (AB_FS / 1000u)));
}
static uint32_t knob_ms(uint32_t k) { return k * k * 3u / 10u; }   /* 0..100 -> 0..3000 ms */

/* a pad starts: semis on top of its own pitch (keys mode), vel 1..127 */
static void pad_on(uint32_t p, int32_t semis, uint32_t vel)
{
    const pad_t *q = &pd[p];
    voice_t *v = 0;
    uint32_t i, n = sm_len[p], best = 0xFFFFFFFFu;
    if (p >= PD_N || !sm_src[p] || n < 64u)
        return;
    for (i = 0; i < PD_VOICES; i++) {
        voice_t *w = &vc[i];
        if (q->choke && w->on && w->choke == q->choke)
            w->kill = 1;                          /* the same choke group: cut */
        if (q->mode != M_ONESHOT && w->on && w->pad == p && !w->rel && semis == 0)
            w->rel = 1;                           /* (a gate / loop pad again: the old one let go) */
    }
    for (i = 0; i < PD_VOICES; i++)
        if (!vc[i].on) { v = &vc[i]; break; }
    if (!v)
        for (i = 0; i < PD_VOICES; i++)
            if (vc[i].age < best) { best = vc[i].age; v = &vc[i]; }
    v->on = 0;
    v->pad = (uint8_t)p;
    v->s0 = (uint32_t)((uint64_t)n * q->start / 1000u);
    v->s1 = (uint32_t)((uint64_t)n * (q->end > 1000u ? 1000u : q->end) / 1000u);
    if (v->s1 < v->s0 + 32u) v->s1 = v->s0 + 32u > n ? n : v->s0 + 32u;
    v->rev = q->rev;
    v->pos = (v->rev ? v->s1 - 1u : v->s0) << 12;
    v->inc = (uint32_t)(((uint64_t)sm_rate[p] * 4096u / AB_FS * cents_q16((q->pitch + semis) * 100 + q->fine)) >> 16);
    if (!v->inc) v->inc = 1;
    v->blk = -1;
    v->env = 0;
    voice_ms(v, knob_ms(q->atk), knob_ms(q->rel) + 3u);
    {
        int32_t g = (int32_t)q->vol * (int32_t)vel * 18000 / (100 * 127), pan = q->pan;
        v->gl = g * (pan <= 50 ? 100 : (100 - pan) * 2) / 100;
        v->gr = g * (pan >= 50 ? 100 : pan * 2) / 100;
    }
    v->k = q->cut >= 100 ? 32767 : (int32_t)(400 + q->cut * q->cut * 3);
    v->lp[0] = v->lp[1] = 0;
    v->mode = q->mode;
    v->fmt = sm_fmt[p];
    v->choke = q->choke;
    v->held = 1;
    v->rel = 0;
    v->kill = 0;
    v->off_at = 0;
    v->age = ++vc_age;
    v->on = 1;
    pd_st.hit64 |= (uint64_t)1 << p;
    PD_OUT(0x09u | 0x90u << 8 | (36u + p) << 16 | (vel & 0x7Fu) << 24);   /* (the phone lights the pad) */
}
static void pad_off(uint32_t p)                   /* a key let go: its GATE and LOOP voices release */
{
    uint32_t i;
    for (i = 0; i < PD_VOICES; i++)
        if (vc[i].on && vc[i].pad == p && vc[i].held) {
            vc[i].held = 0;
            if (vc[i].mode != M_ONESHOT) vc[i].rel = 1;
        }
}
static void voices_all_off(void)
{
    uint32_t i;
    for (i = 0; i < PD_VOICES; i++) vc[i].kill = 1;
}

/* one voice's block, added to l, r */
static void voice_run(voice_t *v, int32_t *l, int32_t *r, uint32_t n)
{
    uint32_t i;
    const uint8_t *src = sm_src[v->pad];
    if (!src) { v->on = 0; return; }
    for (i = 0; i < n; i++) {
        uint32_t ip = v->pos >> 12, fr = v->pos & 4095u;
        int32_t a, c, x;
        if (v->fmt == SF_ULAW) {                         /* (random access: no blocks) */
            a = ULAW[src[ip]];
            c = ip + 1u < sm_len[v->pad] ? ULAW[src[ip + 1u]] : a;
        } else if (v->fmt == SF_PCM16) {
            const int16_t *w = (const int16_t *)(const void *)src;
            a = w[ip];
            c = ip + 1u < sm_len[v->pad] ? w[ip + 1u] : a;
        } else {
            uint32_t b = ip / SM_BLK, o = ip % SM_BLK;
            if ((int32_t)b != v->blk) {
                adpcm_block(src + b * SM_BLKB, v->c);
                v->blk = (int32_t)b;
            }
            a = v->c[o];
            c = o + 1u < SM_BLK ? v->c[o + 1u] : a;
        }
        x = a + (((c - a) * (int32_t)fr) >> 12);
        /* the envelope */
        if (v->kill) { v->env -= 65536 / 220; if (v->env <= 0) { v->on = 0; return; } }
        else if (v->rel) { v->env -= v->er; if (v->env <= 0) { v->on = 0; return; } }
        else if (v->env < 65536) { v->env += v->ea; if (v->env > 65536) v->env = 65536; }
        x = (x * (v->env >> 1)) >> 15;
        if (v->k < 32767) { v->lp[0] += ((x - v->lp[0]) * v->k) >> 15; v->lp[1] += ((v->lp[0] - v->lp[1]) * v->k) >> 15; x = v->lp[1]; }
        l[i] += (x * v->gl) >> 15;
        r[i] += (x * v->gr) >> 15;
        /* move on */
        if (!v->rev) {
            v->pos += v->inc;
            if ((v->pos >> 12) >= v->s1) {
                if (v->mode == M_LOOP && !v->rel) v->pos -= (v->s1 - v->s0) << 12;
                else { v->on = 0; return; }
            }
        } else {
            if (v->pos < v->inc + (v->s0 << 12)) {
                if (v->mode == M_LOOP && !v->rel) v->pos += (v->s1 - v->s0) << 12;
                else { v->on = 0; return; }
            }
            v->pos -= v->inc;
        }
    }
}

/* ---------------------------------------------------------------- sequencer --- */
static uint32_t pat_ticks(uint32_t k) { uint32_t b = pt[k].bars; return (b == 1u || b == 2u || b == 4u ? b : 1u) * 4u * TPB; }
static uint32_t ev_eff(const ev_t *e)             /* with swing: the odd 16ths later */
{
    uint32_t t = e->tick;
    if (sg.swing && t % (2u * TP16) == TP16)
        t += (uint32_t)sg.swing * (TP16 - 2u) / 100u;
    return t;
}
static void seq_tick(uint32_t t)                  /* tick t of the pattern playing */
{
    pat_t *p = &pt[pd_st.pat];
    uint32_t i;
    for (i = 0; i < p->n; i++) {
        const ev_t *e = &p->e[i];
        if (ev_eff(e) == t && e->pad < PD_N) {
            uint32_t k;
            if (e->vel & 0x80u) { p->e[i].vel &= 0x7Fu; continue; }   /* (recorded a moment early: not twice) */
            pad_on(e->pad, 0, e->vel ? e->vel : 100u);
            if (pd[e->pad].mode != M_ONESHOT)
                for (k = 0; k < PD_VOICES; k++)
                    if (vc[k].on && vc[k].age == vc_age) { vc[k].held = 0; vc[k].off_at = pd_st.ticks_all + (e->len ? e->len : TP16); }
        }
    }
    if (t % TPB == 0u && (sg.metro || pd_st.rec)) {   /* the click: higher on the bar */
        pd_st.click = AB_FS / 40u;
        pd_st.click_inc = t % (4u * TPB) == 0u ? 0x0B000000u : 0x07400000u;
    }
}
static int pat_used(uint32_t k) { return pt[k].n != 0u; }
static void seq_advance(uint32_t n)               /* n samples of time */
{
    uint32_t inc = (uint32_t)sg.bpm * TPB * 65536u / (60u * AB_FS) * n;   /* ticks Q16 */
    if (!pd_st.playing) return;
    pd_st.tacc += inc;
    while (pd_st.tacc >= 65536u) {
        uint32_t k;
        pd_st.tacc -= 65536u;
        if (pd_st.tick % 4u == 0u) PD_OUT(0x0Fu | 0xF8u << 8);   /* (the clock out, 24 a beat: the phone's playhead) */
        seq_tick(pd_st.tick);
        pd_st.ticks_all++;
        for (k = 0; k < PD_VOICES; k++)
            if (vc[k].on && vc[k].off_at && pd_st.ticks_all >= vc[k].off_at) { vc[k].rel = 1; vc[k].off_at = 0; }
        if (++pd_st.tick >= pat_ticks(pd_st.pat)) {   /* the pattern's end: the next one, or the chain's */
            pd_st.tick = 0;
            if (pd_st.pat_next != pd_st.pat) pd_st.pat = pd_st.pat_next;
            else if (sg.chain) {
                uint32_t j;
                for (j = 1; j <= PT_N; j++) {
                    uint32_t c = (pd_st.pat + j) % PT_N;
                    if (pat_used(c)) { pd_st.pat = pd_st.pat_next = (uint8_t)c; break; }
                }
            }
        }
    }
}

/* ---------------------------------------------------------------- mix effects --- */
#define FXD_N 16384u                      /* each delay: 16384 samples at half rate (0.74 s) */
#define CAP_N 32768u                      /* the capture ring (STUTTER, REVERSE): 0.74 s */
#ifndef PD_POOL
#define PD_POOL
#endif

static int16_t fx_dl[2][FXD_N] PD_POOL;       /* DUB, TEMPO */
static int16_t fx_cap[CAP_N] PD_POOL;
static int16_t fx_comb[2][1024] PD_POOL;
static int16_t fx_fl[2][512] PD_POOL;
static int16_t fx_ps[2048] PD_POOL;
#define RV_C0 1116u
#define RV_C1 1188u
#define RV_C2 1277u
#define RV_C3 1356u
#define RV_A0 556u
#define RV_A1 441u
static int16_t fx_rv[RV_C0 + RV_C1 + RV_C2 + RV_C3 + RV_A0 + RV_A1] PD_POOL;
static struct {
    uint32_t cw, combw, flw, psw, rvw[6];
    uint32_t dw[2], dacc[2];
    int32_t dlp[2], dhold[2];
    uint32_t ring_ph, fl_ph, ps_ph;
    int32_t svf_l[2][2], svf_b[2][2];     /* [hi/lo][channel] */
    int32_t crush_hold[2]; uint32_t crush_n;
    int32_t dirt_lp[2];
    int32_t gate_g, cut_g;
    uint32_t stut_start, stut_len, stut_t; uint8_t stut_on;
    uint32_t rev_end, rev_t;
    int32_t rv_lp[4];
    int32_t comp_env;
    uint8_t cut_state;
    uint32_t cut_last16, cut_start, cut_t, gate_t;
} fx;
static const uint16_t DIV_T[7] = {12, 16, 24, 32, 36, 48, 96};          /* ticks: 1/32 .. 1/4 */
static uint32_t div_samples(uint32_t ticks) { return (uint32_t)((uint64_t)ticks * 60u * AB_FS / ((uint32_t)sg.bpm * TPB)); }
static inline int32_t sat(int32_t x) { return pd_clamp(x, -32767, 32767); }
static inline int32_t soft(int32_t x)               /* a cubic soft clip, Q15 */
{
    int32_t q = pd_clamp(x, -49152, 49152) >> 1, x2 = (q * q) >> 14, x3 = (x2 * q) >> 14;
    return (q - ((x3 * 4855) >> 15)) * 2;
}
static inline int32_t fx_sin(uint32_t ph)
{
    uint32_t i = ph >> 22, fr = (ph >> 6) & 0xFFFFu;
    int32_t a = AB_SINE[i], b = AB_SINE[i + 1u];
    return a + (((b - a) * (int32_t)fr) >> 16);
}
static uint32_t hz_inc(uint32_t hz100) { return (uint32_t)((uint64_t)hz100 * 4294967296ull / (100u * AB_FS)); }
static uint32_t knob_hz(uint32_t k, uint32_t lo, uint32_t hi)   /* lo..hi (Hz x100), exponential over 0..100 */
{
    uint32_t oct = 0, r = hi / (lo ? lo : 1u);
    while (r > 1u) { r >>= 1; oct++; }
    return (uint32_t)(((uint64_t)lo * cents_q16((int32_t)(k * oct * 1200u / 100u))) >> 16);
}
static void svf(int32_t *lp, int32_t *bp, int32_t x, int32_t f, int32_t q, int32_t *hp)
{
    int32_t h;
    *lp += (f * *bp) >> 14;
    h = pd_clamp(x - *lp - ((q * *bp) >> 14), -131071, 131071);
    *bp = pd_clamp(*bp + ((f * h) >> 14), -65535, 65535);
    *lp = pd_clamp(*lp, -65535, 65535);
    *hp = h;
}

static void fx_run(int32_t *l, int32_t *r, uint32_t n)
{
    uint16_t on = sg.fxon;
    uint32_t i;
    /* the capture ring runs always (STUTTER and REVERSE look back into it) */
    for (i = 0; i < n; i++) fx_cap[(fx.cw + i) & (CAP_N - 1u)] = (int16_t)sat((l[i] + r[i]) >> 1);
    if (!on) { fx.cw += n; fx.stut_on = 0; return; }

    if ((on >> FX_GATE) & 1u) {                       /* a trance gate on the tempo: 1/4 1/8 1/16 1/32 */
        static const uint8_t GD[4] = {96, 48, 24, 12};
        uint32_t per = div_samples(GD[pd_clamp(sg.fxa[FX_GATE] * 4 / 101, 0, 3)]) | 1u;
        int32_t depth = sg.fxb[FX_GATE] * 327;
        for (i = 0; i < n; i++) {
            int32_t g = (fx.gate_t++ % per) < per / 2u ? 32767 : 32767 - depth;
            fx.gate_g += (g - fx.gate_g) >> 6;
            l[i] = (l[i] * fx.gate_g) >> 15; r[i] = (r[i] * fx.gate_g) >> 15;
        }
    }
    if ((on >> FX_CUTTER) & 1u) {                     /* each 16th (or 8th): kept, cut, or the last one again */
        uint32_t d16 = sg.fxb[FX_CUTTER] < 50 ? TP16 : TP16 * 2u, cur = pd_st.tick / d16;
        if (cur != fx.cut_last16) {
            fx.cut_last16 = cur;
            fx.cut_state = (pd_rand() % 100u) < sg.fxa[FX_CUTTER] ? (uint8_t)(1u + (pd_rand() & 1u)) : 0u;
            if (fx.cut_state == 2u) { fx.cut_start = fx.cw - div_samples(d16); fx.cut_t = 0; }
        }
        for (i = 0; i < n; i++) {
            int32_t g = fx.cut_state == 1u ? 0 : 32767;
            fx.cut_g += (g - fx.cut_g) >> 5;
            if (fx.cut_state == 2u) {
                int32_t s = fx_cap[(fx.cut_start + (fx.cut_t++ % (div_samples(d16) | 1u))) & (CAP_N - 1u)];
                l[i] = r[i] = s;
            } else { l[i] = (l[i] * fx.cut_g) >> 15; r[i] = (r[i] * fx.cut_g) >> 15; }
        }
    }
    if ((on >> FX_STUTTER) & 1u) {                    /* the last division, again and again */
        uint32_t len = div_samples(DIV_T[pd_clamp(sg.fxa[FX_STUTTER] * 7 / 101, 0, 6)]);
        int32_t wet = sg.fxb[FX_STUTTER] * 327;
        if (len >= CAP_N) len = CAP_N - 1u;
        if (!fx.stut_on || len != fx.stut_len) { fx.stut_on = 1; fx.stut_len = len; fx.stut_start = fx.cw - len; fx.stut_t = 0; }
        for (i = 0; i < n; i++) {
            int32_t s = fx_cap[(fx.stut_start + (fx.stut_t++ % (len | 1u))) & (CAP_N - 1u)];
            l[i] += (((s - l[i]) * wet) >> 15); r[i] += (((s - r[i]) * wet) >> 15);
        }
    } else fx.stut_on = 0;
    if ((on >> FX_REVERSE) & 1u) {                    /* each segment played backwards */
        uint32_t len = div_samples(DIV_T[pd_clamp(sg.fxa[FX_REVERSE] * 7 / 101, 0, 6)]);
        int32_t wet = sg.fxb[FX_REVERSE] * 327;
        if (len >= CAP_N / 2u) len = CAP_N / 2u - 1u;
        for (i = 0; i < n; i++) {
            int32_t s;
            if (fx.rev_t >= len) { fx.rev_t = 0; fx.rev_end = fx.cw + i; }
            s = fx_cap[(fx.rev_end - 1u - fx.rev_t++) & (CAP_N - 1u)];
            l[i] += (((s - l[i]) * wet) >> 15); r[i] += (((s - r[i]) * wet) >> 15);
        }
    }
    fx.cw += n;
    if ((on >> FX_PITCH) & 1u) {                      /* two heads crossfaded: -12..+12 semitones */
        int32_t semi = (sg.fxa[FX_PITCH] - 50) * 24 / 100, wet = sg.fxb[FX_PITCH] * 327;
        uint32_t rate = cents_q16(semi * 100);     /* Q16 */
        for (i = 0; i < n; i++) {
            int32_t m = (l[i] + r[i]) >> 1, s, d0, d1, w;
            fx_ps[fx.psw & 2047u] = (int16_t)sat(m);
            fx.ps_ph += 65536u - rate;               /* the heads drift back (down) or forward (up) */
            d0 = (int32_t)((fx.ps_ph >> 16) & 1023u);
            d1 = (d0 + 512) & 1023;
            w = d0 < 512 ? d0 : 1023 - d0;           /* triangle 0..511 */
            s = (fx_ps[(fx.psw - 1u - (uint32_t)d0) & 2047u] * w + fx_ps[(fx.psw - 1u - (uint32_t)d1) & 2047u] * (511 - w)) / 511;
            fx.psw++;
            l[i] += (((s - l[i]) * wet) >> 15); r[i] += (((s - r[i]) * wet) >> 15);
        }
    }
    if ((on >> FX_RING) & 1u) {
        uint32_t inc = hz_inc(knob_hz(sg.fxa[FX_RING], 3000, 200000));
        int32_t wet = sg.fxb[FX_RING] * 327;
        for (i = 0; i < n; i++) {
            int32_t m = fx_sin(fx.ring_ph);
            fx.ring_ph += inc;
            l[i] += ((((l[i] * m) >> 15) - l[i]) * wet) >> 15;
            r[i] += ((((r[i] * m) >> 15) - r[i]) * wet) >> 15;
        }
    }
    if ((on >> FX_CRUSH) & 1u) {
        uint32_t bits = 16u - (uint32_t)sg.fxa[FX_CRUSH] * 12u / 100u, hold = 1u + (uint32_t)sg.fxb[FX_CRUSH] / 6u;
        int32_t mask = ~((1 << (16u - bits)) - 1);
        for (i = 0; i < n; i++) {
            if (++fx.crush_n >= hold) { fx.crush_n = 0; fx.crush_hold[0] = sat(l[i]) & mask; fx.crush_hold[1] = sat(r[i]) & mask; }
            l[i] = fx.crush_hold[0]; r[i] = fx.crush_hold[1];
        }
    }
    if ((on >> FX_DIRT) & 1u) {
        int32_t g = 256 + sg.fxa[FX_DIRT] * 40, k = 2000 + sg.fxb[FX_DIRT] * 300;
        for (i = 0; i < n; i++) {
            int32_t a = soft((l[i] * g) >> 8), b = soft((r[i] * g) >> 8);
            fx.dirt_lp[0] += ((a - fx.dirt_lp[0]) * k) >> 15; fx.dirt_lp[1] += ((b - fx.dirt_lp[1]) * k) >> 15;
            l[i] = fx.dirt_lp[0] * 3 / 4; r[i] = fx.dirt_lp[1] * 3 / 4;
        }
    }
    if ((on >> FX_COMB) & 1u) {
        uint32_t d = AB_FS * 100u / knob_hz(sg.fxa[FX_COMB], 4500, 200000);
        int32_t fb = sg.fxb[FX_COMB] * 310;
        if (d > 1023u) d = 1023u;
        if (d < 2u) d = 2u;
        for (i = 0; i < n; i++) {
            int32_t yl = fx_comb[0][(fx.combw - d) & 1023u], yr = fx_comb[1][(fx.combw - d) & 1023u];
            fx_comb[0][fx.combw & 1023u] = (int16_t)sat(l[i] + ((yl * fb) >> 15));
            fx_comb[1][fx.combw & 1023u] = (int16_t)sat(r[i] + ((yr * fb) >> 15));
            fx.combw++;
            l[i] = (l[i] + yl) >> 1; r[i] = (r[i] + yr) >> 1;
        }
    }
    if ((on >> FX_FLANGER) & 1u) {                    /* DEPTH under half: vibrato (wet only); over: a flanger */
        uint32_t inc = hz_inc(knob_hz(sg.fxa[FX_FLANGER], 5, 800));
        int32_t vib = sg.fxb[FX_FLANGER] < 50, depth = vib ? sg.fxb[FX_FLANGER] * 2 : (sg.fxb[FX_FLANGER] - 50) * 2;
        for (i = 0; i < n; i++) {
            int32_t m = fx_sin(fx.fl_ph), dd = 40 + (((m + 32768) * (depth * 3 + 20)) >> 16), yl, yr;
            fx.fl_ph += inc;
            yl = fx_fl[0][(fx.flw - (uint32_t)dd) & 511u]; yr = fx_fl[1][(fx.flw - (uint32_t)dd) & 511u];
            fx_fl[0][fx.flw & 511u] = (int16_t)sat(l[i] + (vib ? 0 : yl / 2));
            fx_fl[1][fx.flw & 511u] = (int16_t)sat(r[i] + (vib ? 0 : yr / 2));
            fx.flw++;
            if (vib) { l[i] = yl; r[i] = yr; } else { l[i] = (l[i] + yl) >> 1; r[i] = (r[i] + yr) >> 1; }
        }
    }
    {                                                 /* the two filters */
        uint32_t k;
        for (k = 0; k < 2u; k++) {
            uint32_t id = k ? FX_LOPASS : FX_HIPASS;
            if ((on >> id) & 1u) {
                uint32_t hz = knob_hz(sg.fxa[id], 3000, 1800000) / 100u;
                int32_t f = (int32_t)(hz * 2334u / 1000u), q = 32767 - sg.fxb[id] * 300, h;
                f = pd_clamp(f, 10, 14000);
                for (i = 0; i < n; i++) {
                    svf(&fx.svf_l[k][0], &fx.svf_b[k][0], l[i] >> 1, f, q >> 1, &h);
                    l[i] = (k ? fx.svf_l[k][0] : h) << 1;
                    svf(&fx.svf_l[k][1], &fx.svf_b[k][1], r[i] >> 1, f, q >> 1, &h);
                    r[i] = (k ? fx.svf_l[k][1] : h) << 1;
                }
            }
        }
    }
    {                                                 /* the delays, at half rate */
        uint32_t k;
        for (k = 0; k < 2u; k++) {
            uint32_t id = k ? FX_TEMPO : FX_DUB, d;
            int32_t fb;
            if (!((on >> id) & 1u)) continue;
            d = k ? div_samples(DIV_T[pd_clamp(sg.fxa[FX_TEMPO] * 7 / 101, 0, 6)]) / 2u
                  : (uint32_t)(AB_FS / 2u) * (5u + (uint32_t)sg.fxa[FX_DUB] * 95u / 100u) / 100u;
            if (d >= FXD_N - 2u) d = FXD_N - 2u;
            if (d < 4u) d = 4u;
            fb = sg.fxb[id] * 300;
            for (i = 0; i < n; i++) {
                int32_t y = fx_dl[k][(fx.dw[k] - d) & (FXD_N - 1u)];
                if (++fx.dacc[k] & 1u) {
                    int32_t in = ((l[i] + r[i]) >> 1) + ((y * fb) >> 15);
                    if (!k) { fx.dlp[k] += ((in - fx.dlp[k]) * 9000) >> 15; in = soft(fx.dlp[k]); }   /* (dub: dark, warm) */
                    fx_dl[k][fx.dw[k]++ & (FXD_N - 1u)] = (int16_t)sat(in);
                }
                l[i] += y >> 1; r[i] += y >> 1;
            }
        }
    }
    if ((on >> FX_REVERB) & 1u) {                     /* four combs, two allpasses (Schroeder) */
        static const uint16_t CL[4] = {RV_C0, RV_C1, RV_C2, RV_C3};
        int32_t g = 22000 + sg.fxa[FX_REVERB] * 98, wet = sg.fxb[FX_REVERB] * 327;
        for (i = 0; i < n; i++) {
            int32_t in = (l[i] + r[i]) >> 2, acc = 0, base = 0, k;
            for (k = 0; k < 4; k++) {
                int16_t *b = fx_rv + base;
                uint32_t w = fx.rvw[k] % CL[k];
                int32_t y = b[w];
                fx.rv_lp[k] += ((y - fx.rv_lp[k]) * 20000) >> 15;
                b[w] = (int16_t)sat(in + ((fx.rv_lp[k] * g) >> 15));
                fx.rvw[k]++;
                acc += y;
                base += CL[k];
            }
            acc >>= 2;
            {
                static const uint16_t AL[2] = {RV_A0, RV_A1};
                for (k = 0; k < 2; k++) {
                    int16_t *b = fx_rv + base;
                    uint32_t w = fx.rvw[4 + k] % AL[k];
                    int32_t y = b[w], x = acc;
                    b[w] = (int16_t)sat(x + (y >> 1));
                    acc = y - (x >> 1);
                    fx.rvw[4 + k]++;
                    base += AL[k];
                }
            }
            l[i] += (((acc * 2) - l[i] / 2) * wet) >> 15;
            r[i] += (((acc * 2) - r[i] / 2) * wet) >> 15;
        }
    }
    if ((on >> FX_COMP) & 1u) {                       /* a peak compressor, parallel */
        int32_t th = 32767 - sg.fxa[FX_COMP] * 300, wet = sg.fxb[FX_COMP] * 327;
        for (i = 0; i < n; i++) {
            int32_t a = l[i] < 0 ? -l[i] : l[i], b = r[i] < 0 ? -r[i] : r[i], pk = a > b ? a : b, g;
            fx.comp_env += pk > fx.comp_env ? (pk - fx.comp_env) >> 4 : -((fx.comp_env - pk) >> 11);
            g = fx.comp_env > th ? (int32_t)((int64_t)(th + (fx.comp_env - th) / 4) * 32767 / fx.comp_env) : 32767;
            g = (int32_t)((int64_t)g * (32767 + (32767 - th) / 2) >> 15);   /* make-up */
            l[i] += ((((l[i] * g) >> 15) - l[i]) * wet) >> 15;
            r[i] += ((((r[i] * g) >> 15) - r[i]) * wet) >> 15;
        }
    }
}

/* ---------------------------------------------------------------- resampling --- */
#define RS_MAXBLK 500u                    /* 8 s at 16 kHz */
static uint8_t rsm_buf[RS_MAXBLK * SM_BLKB] PD_POOL;
static struct {
    volatile uint8_t on;                  /* recording */
    uint32_t nblk, frac;                  /* blocks done; 44.1 -> 16 kHz */
    int16_t acc[SM_BLK];
    uint32_t na;
    ima_t st;
    int32_t lp;
} rsm;
static void rs_start(void) { rsm.nblk = 0; rsm.na = 0; rsm.frac = 0; rsm.st.pred = 0; rsm.st.idx = 0; rsm.lp = 0; rsm.on = 1; }
static void rs_feed(const int32_t *l, const int32_t *r, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n && rsm.on; i++) {
        int32_t m = (l[i] + r[i]) >> 1;
        rsm.lp += ((m - rsm.lp) * 14000) >> 15;              /* (below 8 kHz before 16 kHz) */
        rsm.frac += 16000u;
        if (rsm.frac >= AB_FS) {
            rsm.frac -= AB_FS;
            rsm.acc[rsm.na++] = (int16_t)sat(rsm.lp);
            if (rsm.na == SM_BLK) {
                adpcm_enc_block(&rsm.st, rsm.acc, rsm_buf + rsm.nblk * SM_BLKB);
                rsm.na = 0;
                if (++rsm.nblk >= RS_MAXBLK) rsm.on = 0;
            }
        }
    }
}


/* ---------------------------------------------------------------- LEAD --- */
/* three comb resonators (a delay a period long, fed back through a low pass): what goes in is the pads' own sound, what
 * comes out rings at the resonator's pitch - the drums sing the arp's notes. RING how long they ring, TONE how bright,
 * MIX how loud. The arp runs on its own clock at the song's tempo (playing or not): UP DOWN UP DN RANDOM over the
 * chord (TRIAD 7TH SUS POWER or the whole SCALE, from the song's root, OCT octaves), CHORD all at once each step,
 * DRONE the chord held, KEYS the notes played in KEYS mode. GATE: how long a step rings before it lets go. */
#define LR_N 3u
#define LR_BUF 2048u
static int16_t lr_buf[LR_N][LR_BUF] PD_POOL;
static struct {
    uint32_t w[LR_N], dly[LR_N];          /* write place; delay Q8 */
    int32_t lp[LR_N], gate[LR_N], gv[LR_N];
    uint32_t off_at[LR_N];
    uint32_t tacc, tick, step, nextr, idx;
    int32_t dir;
    int8_t key_note[LR_N];
    uint8_t keys_on;
} ld;
static uint32_t ld_rand = 0xACE1u;
static int32_t ld_chord(int32_t *o)               /* the chord's notes, MIDI (CHROMATIC builds its chords as MAJOR) */
{
    static const int8_t DEG[5][8] = {{0, 2, 4, -1}, {0, 2, 4, 6, -1}, {0, 3, 4, -1}, {0, 4, 7, -1}, {0, 1, 2, 3, 4, 5, 6, -1}};
    uint32_t sc = sg.scale % 9u ? sg.scale % 9u : 1u;
    int32_t n = 0, k, len = SCALE_LEN[sc], base = 48 + (int32_t)sg.root - 12 + ((int32_t)sg.loct - 2) * 12;
    const int8_t *d = DEG[sg.lchord % 5u];
    for (k = 0; d[k] >= 0 && n < 8; k++)
        o[n++] = base + SCALE[sc][d[k] % len] + 12 * (d[k] / len);
    return n;
}
static void ld_note(uint32_t r, int32_t note, uint32_t ticks)
{
    uint32_t fq16;
    note = pd_clamp(note, 24, 108);
    fq16 = (uint32_t)(((uint64_t)440u * cents_q16((note - 69) * 100)));   /* Hz, Q16 */
    ld.dly[r] = (uint32_t)(((uint64_t)AB_FS << 24) / fq16);
    if (ld.dly[r] > (LR_BUF - 4u) * 256u) ld.dly[r] = (LR_BUF - 4u) * 256u;
    ld.gate[r] = 1;
    ld.off_at[r] = ticks ? ld.tick + ticks : 0u;
}
static void ld_tick(void)                         /* the arp's tick (96 a beat) */
{
    static const uint8_t RT[5] = {48, 32, 24, 16, 12};
    uint32_t rate = RT[sg.lrate % 5u], gate, r;
    int32_t ch[8], n;
    ld.tick++;
    for (r = 0; r < LR_N; r++)
        if (ld.off_at[r] && ld.tick >= ld.off_at[r]) { ld.gate[r] = 0; ld.off_at[r] = 0; }
    if (sg.lmode == L_OFF || sg.lmode == L_KEYS) return;
    if (ld.tick % rate) return;
    n = ld_chord(ch);
    gate = rate * (sg.lgate ? sg.lgate : 50u) / 100u;
    if (!gate) gate = 1;
    if (sg.lmode == L_DRONE) { for (r = 0; r < LR_N && (int32_t)r < n; r++) ld_note(r, ch[r], 0); return; }
    if (sg.lmode == L_CHORD) { for (r = 0; r < LR_N && (int32_t)r < n; r++) ld_note(r, ch[r], gate); return; }
    {
        int32_t k;
        if (sg.lmode == L_RANDOM) { ld_rand = ld_rand * 1103515245u + 12345u; k = (int32_t)((ld_rand >> 16) % (uint32_t)n); }
        else if (sg.lmode == L_DOWN) k = n - 1 - (int32_t)(ld.idx++ % (uint32_t)n);
        else if (sg.lmode == L_UPDOWN && n > 1) { uint32_t per = 2u * (uint32_t)n - 2u, p = ld.idx++ % per; k = (int32_t)(p < (uint32_t)n ? p : per - p); }
        else k = (int32_t)(ld.idx++ % (uint32_t)n);
        ld_note(ld.nextr, ch[k], gate);
        ld.nextr = (ld.nextr + 1u) % LR_N;      /* (the last ones ring on, round robin) */
    }
}
static void lead_key(int32_t semis, uint32_t on)  /* KEYS mode with LEAD on KEYS: the lead plays the keys */
{
    uint32_t r;
    int32_t note = 60 + semis;
    if (on) { r = ld.nextr; ld.nextr = (ld.nextr + 1u) % LR_N; ld.key_note[r] = (int8_t)note; ld_note(r, note, 0); }
    else for (r = 0; r < LR_N; r++) if (ld.key_note[r] == note && ld.gate[r]) { ld.gate[r] = 0; ld.key_note[r] = 0; }
}
static void lead_run(const int32_t *bl, const int32_t *br, int32_t *l, int32_t *r, uint32_t n)
{
    uint32_t i, k, inc = (uint32_t)sg.bpm * TPB * 65536u / (60u * AB_FS) * n;
    int32_t fbmax = 29000 + sg.lring * 37, tone = 3000 + sg.ltone * 290, mix = sg.lmix * 300;
    ld.tacc += inc;                                /* (its own clock: the arp goes on, the transport stopped or not) */
    while (ld.tacc >= 65536u) { ld.tacc -= 65536u; ld_tick(); }
    if (sg.lmode == L_OFF || !sg.lmix) return;
    for (k = 0; k < LR_N; k++) {
        int16_t *b = lr_buf[k];
        int32_t target = ld.gate[k] ? fbmax : fbmax / 2;   /* (let go: it dies away quickly) */
        uint32_t ip = ld.dly[k] >> 8, fr = ld.dly[k] & 255u;
        if (!ld.dly[k]) continue;
        for (i = 0; i < n; i++) {
            int32_t y0 = b[(ld.w[k] - ip) & (LR_BUF - 1u)], y1 = b[(ld.w[k] - ip - 1u) & (LR_BUF - 1u)], y, in;
            y = y0 + (((y1 - y0) * (int32_t)fr) >> 8);
            ld.gv[k] += (target - ld.gv[k]) >> 9;
            ld.lp[k] += ((y - ld.lp[k]) * tone) >> 15;
            in = ((bl[i] + br[i]) >> 3) * (ld.gate[k] ? 1 : 0);
            b[ld.w[k]++ & (LR_BUF - 1u)] = (int16_t)sat(in + ((ld.lp[k] * ld.gv[k]) >> 15));
            y = (ld.lp[k] * mix) >> 15;
            l[i] += k == 1u ? y / 2 : k == 0u ? y : y / 3;   /* (spread across) */
            r[i] += k == 1u ? y / 2 : k == 2u ? y : y / 3;
        }
    }
}

/* ---------------------------------------------------------------- render --- */
static void dsp_init(void)
{
    sg.bpm = 120; sg.quant = 1; sg.metro = 0;
    pd_st.outg = 32768;
    pd_st.master = 26000;
    sg.master_cut = 64;
    {
        uint32_t k;
        for (k = 0; k < 256u; k++) ULAW[k] = ulaw_dec((uint8_t)k);
    }
    sg.lmode = L_OFF; sg.lrate = 2; sg.lring = 70; sg.lmix = 60; sg.loct = 2; sg.ltone = 55; sg.lgate = 60; sg.lchord = 0;
}
static void dsp_render(int32_t *out, uint32_t n)      /* n == AB_BLOCK; out: L, R interleaved, Q15 */
{
    static int32_t l[AB_BLOCK], r[AB_BLOCK], bl[AB_BLOCK], br[AB_BLOCK];
    uint32_t i, k;
    int32_t master;
    seq_advance(n);
    for (i = 0; i < n; i++) l[i] = r[i] = 0;
    for (k = 0; k < PD_VOICES; k++)
        if (vc[k].on) voice_run(&vc[k], l, r, n);
    for (i = 0; i < n; i++) { bl[i] = l[i]; br[i] = r[i]; }
    lead_run(bl, br, l, r, n);                        /* (the pads' sound into the LEAD's resonators) */
    fx_run(l, r, n);
    if (sg.master_cut != 64u) {                       /* ALGORITHM: the DJ filter (down: low pass, up: high pass) */
        int32_t hp = sg.master_cut > 64u, d = hp ? sg.master_cut - 64 : 64 - sg.master_cut, h;
        int32_t f = hp ? 60 + d * d * 2 : 14000 - d * 218, q = 26000;
        for (i = 0; i < n; i++) {
            svf(&pd_st.mcut_lp[0], &pd_st.mcut_bp[0], l[i] >> 1, f, q, &h); l[i] = (hp ? h : pd_st.mcut_lp[0]) << 1;
            svf(&pd_st.mcut_lp[1], &pd_st.mcut_bp[1], r[i] >> 1, f, q, &h); r[i] = (hp ? h : pd_st.mcut_lp[1]) << 1;
        }
    }
    if (pd_st.click) {
        for (i = 0; i < n && pd_st.click; i++, pd_st.click--) {
            int32_t c = fx_sin(pd_st.click_ph) * (int32_t)pd_st.click / (int32_t)(AB_FS / 40u) / 5;
            pd_st.click_ph += pd_st.click_inc;
            l[i] += c; r[i] += c;
        }
    }
    if (rsm.on) rs_feed(l, r, n);
    master = pd_st.master;
    if (pd_st.quiet) pd_st.outg = pd_st.outg > 2048 ? pd_st.outg - 2048 : 0;
    else if (pd_st.outg < 32768) pd_st.outg = pd_st.outg + 1024 < 32768 ? pd_st.outg + 1024 : 32768;
    if (pd_st.outg < 32768) master = (master * pd_st.outg) >> 15;
    for (i = 0; i < n; i++) {
        int32_t a = soft(l[i]), b = soft(r[i]), pk;
        out[2 * i] = (a * master) >> 15;
        out[2 * i + 1] = (b * master) >> 15;
        pk = a < 0 ? -a : a;
        if (pk > pd_st.peak) pd_st.peak = pk;
    }
}

/* ---------------------------------------------------------------- the built-in kit --- */
/* sixteen sounds made at the first start (no sample on the FM-1 yet): drums, zaps and tones, as integer synthesis;
 * written into the flash as bank A by the UI. kit_make(k, out, n) -> its length (<= n), 16 kHz */
static const char *const KIT_NAME[16] = {"KICK", "SNARE", "CLAP", "HAT", "OPEN HAT", "TOM", "RIM", "SHAKER",
                                         "ZAP", "LASER", "BLIP", "PSY BASS", "ACID", "STAB", "BELL", "SUB"};
static uint32_t kit_make(uint32_t k, int16_t *o, uint32_t nmax)
{
    static const uint16_t DUR[16] = {450, 300, 300, 80, 400, 400, 80, 150, 250, 350, 120, 300, 300, 300, 900, 600};   /* ms */
    uint32_t n = DUR[k] * 16u, i, ph = 0, ph2 = 0, seed = 0x9E3779B9u + k;
    int32_t env = 32767, lp = 0, lp2 = 0, bp = 0;
    if (n > nmax) n = nmax;
    for (i = 0; i < n; i++) {
        int32_t s = 0, t = (int32_t)i, noise, f;
        seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
        noise = (int32_t)seed >> 16;
        env = (int32_t)((int64_t)env * (32768 - (k == 0 ? 3 : k == 14 ? 2 : k == 15 ? 2 : k == 4 ? 5 : k == 3 || k == 6 ? 40 : 10)) >> 15);
        switch (k) {
        case 0: f = 45 + 240 * 32768 / (32768 + t * 30); ph += (uint32_t)f * 268435u; s = fx_sin(ph); s = soft(s * 3 / 2); break;   /* kick */
        case 1: f = 180 + 120 * 8192 / (8192 + t * 20); ph += (uint32_t)f * 268435u; s = fx_sin(ph) / 2 + noise / 2; break;
        case 2: s = (t % 160 < 60 || t > 480) ? noise : noise / 5; bp += (noise - bp) / 3; s = (s + bp) / 2; break;
        case 3: case 4: lp += (noise - lp) / 2; s = noise - lp; break;                    /* hats: noise, high */
        case 5: f = 90 + 80 * 16384 / (16384 + t * 10); ph += (uint32_t)f * 268435u; s = fx_sin(ph); break;
        case 6: ph += 1800u * 268435u; s = fx_sin(ph) / 2 + noise / 3; break;
        case 7: lp += (noise - lp) / 3; s = (noise - lp) * (t < 800 ? t : 800) / 800; break;
        case 8: f = 2600 * 4096 / (4096 + t * 6); ph += (uint32_t)f * 268435u; s = ph < 0x80000000u ? 20000 : -20000; break;   /* zap */
        case 9: f = 3000 - t / 2; if (f < 80) f = 80; ph += (uint32_t)f * 268435u; s = (int32_t)(ph >> 16) - 32768; s /= 2; break;
        case 10: ph += 1320u * 268435u; ph2 += 2640u * 268435u; s = fx_sin(ph + (uint32_t)fx_sin(ph2) * 40000u); break;
        case 11: ph += 55u * 268435u; s = (int32_t)(ph >> 16) - 32768; lp += ((s - lp) * (2000 + env / 8)) >> 15; s = lp * 2; break;   /* psy bass */
        case 12: ph += 110u * 268435u; s = (int32_t)(ph >> 16) - 32768;
                 svf(&lp2, &bp, s >> 2, 400 + env / 4, 3000, &f); s = soft(lp2 * 6); break;   /* acid */
        case 13: ph += 220u * 268435u; ph2 += 262u * 268435u; s = ((ph < 0x80000000u) ? 12000 : -12000) + ((ph2 < 0x80000000u) ? 12000 : -12000);
                 lp += ((s - lp) * (1500 + env / 6)) >> 15; s = lp; break;
        case 14: ph += 880u * 268435u; ph2 += 2464u * 268435u; s = fx_sin(ph + (uint32_t)fx_sin(ph2) * 20000u); break;     /* bell */
        default: ph += 55u * 268435u; s = fx_sin(ph); break;                                                                  /* sub */
        }
        if (k == 15 || k == 11 || k == 12 || k == 13) { if (t < 32) s = s * t / 32; }
        o[i] = (int16_t)sat((s * env) >> 15);
    }
    return n;
}

/* ROCKET PROSTIR: the engine. A synth of sound objects in space for the FM-1: every voice is an object with a source
 * (wavetables, two-operator FM, a plucked string, a struck bell, shaped noise, an engine), and a path around the
 * listener (passing by, circling, coming from afar, leaving, scattering, swarming, rising); the space renders it:
 * the distance as a delay (so a passing object is heard with its Doppler, scaled from physical to musical), the
 * level and the air's dulling with distance, the side as level and the 0.6 ms between the ears, behind as darker;
 * all into a shared room (field, water, tunnel, hall, cathedral). Three tracks of different roles (PAD holds the
 * chord, ARP walks it and drifts and comes back, LEAD sings the top note with glide, HIT throws one object a note),
 * three modes (PLAY: all tracks on one key; REC: loops track by track; DIALOG: two tracks answer each other), three
 * LFOs and four macro knobs through an 8-slot matrix. Everything in the scale and the key chosen.
 * Integer arithmetic (as ABYSS: the FM-1's core has no fast float). Portable: the host test and the phone include it.
 * Needs AB_FS, AB_SINE, AB_OCT_INC, AB_PITCH_TOP, AB_CUT_F, AB_ENV_STEP, AB_LFO_INC (abyss_tables.h). */
#include <stdint.h>

#ifndef AB_BLOCK
#define AB_BLOCK 32u
#endif
#ifndef PS_POOL
#define PS_POOL
#endif

#define PS_TRACKS 3u
#define PS_VOICES 10u
#define PS_LFOS 3u
#define PS_MACROS 4u
#define PS_SLOTS 8u
#define PS_LOOP_EV 96u
#define PS_DL 1024u                       /* a voice's distance line (23 ms: the Doppler's reach) */
#define PS_KS 1024u                       /* a plucked string's line (down to ~43 Hz) */
#define WT_N 256u                         /* a wavetable frame */
#define WT_FR 8u                          /* frames a table (the morph runs through them) */
#define WT_TABLES 8u
#define TPB 96u                           /* ticks a beat */

static inline int32_t ps_clamp(int32_t x, int32_t lo, int32_t hi) { return x < lo ? lo : x > hi ? hi : x; }

/* ---------------------------------------------------------------- the sound's settings --- */
enum { SRC_WT, SRC_FM, SRC_PLUCK, SRC_BELL, SRC_NOISE, SRC_ENGINE, SRC_COUNT };
static const char *const SRC_NAME[SRC_COUNT] = {"WAVES", "FM", "STRING", "BELL", "NOISE", "ENGINE"};
enum { ROLE_PAD, ROLE_ARP, ROLE_LEAD, ROLE_HIT, ROLE_COUNT };
static const char *const ROLE_NAME[ROLE_COUNT] = {"PAD", "ARP", "LEAD", "HIT"};
enum { PATH_STILL, PATH_PASS, PATH_ORBIT, PATH_COME, PATH_LEAVE, PATH_BURST, PATH_SWARM, PATH_RISE, PATH_COUNT };
static const char *const PATH_NAME[PATH_COUNT] = {"STILL", "PASS BY", "ORBIT", "COMES", "LEAVES", "BURST", "SWARM", "RISE"};
enum { ROOM_FIELD, ROOM_WATER, ROOM_TUNNEL, ROOM_HALL, ROOM_CATHEDRAL, ROOM_COUNT };
static const char *const ROOM_NAME[ROOM_COUNT] = {"FIELD", "WATER", "TUNNEL", "HALL", "CATHEDRAL"};
enum { MODE_PLAY, MODE_REC, MODE_DIALOG, MODE_COUNT };
static const char *const MODE_NAME[MODE_COUNT] = {"PLAY", "REC", "DIALOG"};
enum { LW_SINE, LW_TRI, LW_SAW, LW_SQR, LW_SH, LW_DRIFT, LW_COUNT };
static const char *const LW_NAME[LW_COUNT] = {"SINE", "TRI", "SAW", "SQUARE", "S&H", "DRIFT"};
enum { MS_LFO1, MS_LFO2, MS_LFO3, MS_M1, MS_M2, MS_M3, MS_M4, MS_VEL, MS_NEAR, MS_ENV, MS_COUNT };
static const char *const MS_NAME[MS_COUNT] = {"LFO 1", "LFO 2", "LFO 3", "KNOB 1", "KNOB 2", "KNOB 3", "KNOB 4",
                                              "VELO", "NEAR", "ENV"};
enum { MD_CUT, MD_MORPH, MD_PITCH, MD_LEVEL, MD_DIST, MD_SPEED, MD_PAN, MD_ROOM, MD_DETUNE, MD_TONE, MD_COUNT };
static const char *const MD_NAME[MD_COUNT] = {"CUTOFF", "MORPH", "PITCH", "LEVEL", "DISTANCE", "SPEED", "SIDE",
                                              "ROOM", "DETUNE", "TONE"};
static const char *const WT_NAME[WT_TABLES] = {"SAW>SQR", "HARMONIC", "VOCAL", "GLASS", "ORGAN", "PULSE", "DIGITAL", "BRASS"};

/* 7 tones: chromatic and the usual modes; the keys play degrees of it */
#define SC_N 9u
static const uint8_t SC_LEN[SC_N] = {12, 7, 7, 7, 7, 7, 7, 5, 5};
static const uint8_t SC[SC_N][12] = {{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}, {0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10},
                                     {0, 2, 3, 5, 7, 9, 10}, {0, 1, 3, 5, 7, 8, 10}, {0, 2, 4, 5, 7, 9, 10},
                                     {0, 2, 3, 5, 7, 8, 11}, {0, 2, 4, 7, 9}, {0, 3, 5, 7, 10}};
static const char *const SC_NAME[SC_N] = {"CHROM", "MAJOR", "MINOR", "DORIAN", "PHRYG", "MIXO", "HARM", "PENT+", "PENT-"};

typedef struct {                          /* a track's instrument and its way through space (all 0..127 unless said) */
    uint8_t role, src, table, morph;      /* ROLE_*, SRC_*, wavetable 0..7, its frame 0..127 */
    uint8_t tone, ratio, unison, detune;  /* FM index / string damping / bell hardness / noise colour / engine rough;
                                           * FM ratio 0..15; voices 1..3; their spread */
    uint8_t cut, res, fenv, oct;          /* filter, resonance, filter envelope, octave 0..4 (2 = as played) */
    uint8_t atk, dec, sus, rel;           /* envelope */
    uint8_t path, speed, dist, spread;    /* PATH_*, how fast, how far (0 at the ear .. 127 ~25 m), side spread */
    uint8_t height, chaos, level, room;   /* up/down, randomness of the path, level, into the room */
    uint8_t glide, rate, live, gate;      /* LEAD glide; ARP/HIT rate 0..7; ARP drift; ARP gate */
    uint8_t chord, on, rsv[2];            /* PAD chord 0..4, the track on */
} inst_t;

typedef struct { uint8_t shape, rate, sync, rsv; } lfo_t;              /* LW_*, 0..127, synced 0/1 */
typedef struct { uint8_t src, dst, amt, track; } slot_t;               /* MS_*, MD_*, 0..127 (64 none), 0 all, 1..3 */

typedef struct {                          /* a scene: all a preset holds */
    char name[12];
    uint8_t bpm, scale, root, mode;       /* 60..200, SC_*, 0..11 (C..B), MODE_* */
    uint8_t roomtype, size, doppler, pair;/* ROOM_*, room size, Doppler (0 none .. 127 physical), DIALOG: the 2nd track */
    uint8_t macro[PS_MACROS];
    inst_t t[PS_TRACKS];
    lfo_t lfo[PS_LFOS];
    slot_t slot[PS_SLOTS];
    uint8_t fx[8];                        /* FX_*: the effects after the voices */
} scene_t;
enum { FX_DRIVE, FX_ECHO, FX_FEED, FX_EMIX, FX_RMIX, FX_TONE, FX_LEVEL, FX_RSV2 };   /* LEVEL: the scene's own trim, 64 = as is (0 too) */
#define PS_ECHO 24000u                    /* the echo's line: 0.54 s a side */
static int16_t ps_eL[PS_ECHO] PS_POOL, ps_eR[PS_ECHO] PS_POOL;

static scene_t sc;

/* ---------------------------------------------------------------- state --- */
typedef struct {
    uint8_t on, track, note, vel, rel, mono, fast;   /* fast: let go quickly (the CPU needs the voice) */
    int32_t pitch, pitch_to;              /* 1/64 semitone; LEAD glides */
    uint32_t ph[3], ph2[3];               /* unison phases; FM modulator */
    int32_t env, fenv;                    /* Q16 0..65536 */
    uint8_t stage;                        /* 0 attack 1 decay 2 sustain 3 release */
    int32_t lp, bp;                       /* SVF */
    int32_t ks_lp; uint16_t ks_w, ks_len; /* string */
    int32_t md[3][2];                     /* bell modes: two-pole states */
    int32_t eng_ph, eng_lp, nz_lp, nz_bp; /* engine, noise */
    /* the path: a start, a time through it, the random draw of this object */
    uint32_t t, dur;                      /* samples since it began; the path's length */
    int32_t ax, ay, bx, by;               /* metres Q8: the line, or the centre and the radius for ORBIT */
    int32_t ang, angv;                    /* ORBIT/SWARM: angle Q16 of a turn, speed */
    int32_t x, y, z;                      /* where it is now, metres Q8 */
    int32_t sx, sy;                       /* SWARM drift */
    uint32_t rnd;
    int32_t d_cur, d_to;                  /* the distance delay, samples Q8, ramped through a block */
    int32_t gl, gr, gl_to, gr_to;         /* ear gains Q15 */
    int32_t itd, itd_to;                  /* samples Q8, + = right ear later */
    int32_t air, air_lp[2];               /* the air's dulling coefficient Q15, its states */
    uint16_t dw;                          /* the distance line's write point */
    uint32_t age;
} voice_t;

static int16_t ps_dl[PS_VOICES][PS_DL] PS_POOL;
static int16_t ps_ks[PS_VOICES][PS_KS] PS_POOL;
static int16_t ps_wt[WT_TABLES][2][WT_FR][WT_N] PS_POOL;   /* each table twice: full, and fewer harmonics (high notes) */
#define RV_N 4u
static const uint16_t RV_LEN[RV_N] = {2111, 2711, 3299, 3907};
static int16_t ps_rv[RV_N][4096] PS_POOL;

typedef struct { uint8_t on; uint8_t note, vel; uint16_t tick, len; } lev_t;   /* a loop's note */

static struct {
    volatile int16_t master;              /* Q15, the MASTER pot */
    volatile uint8_t quiet;               /* a fade around a flash erase */
    int32_t outg;
    uint8_t note, gate, drone;            /* (the console's status line) */
    voice_t v[PS_VOICES];
    uint32_t age;
    uint32_t rnd;
    uint8_t vmax, unimax; uint16_t gov_n;    /* what the CPU allows now: voices, unison copies (the governor) */
    /* the keys held (MIDI notes as played, before octave), for the roles */
    uint8_t held[16], nheld;
    uint8_t held_vel;
    /* time */
    uint32_t tick_q16, tick;              /* ticks (96 a beat), running whether playing or not (the arp needs it) */
    uint8_t playing, rec, sel;            /* loops playing; recording; the track the keys play in REC */
    uint8_t mute;                         /* tracks muted (bits) */
    /* loops */
    lev_t loop[PS_TRACKS][PS_LOOP_EV];
    uint8_t loop_n[PS_TRACKS], bars;
    uint8_t loop_on[PS_TRACKS][128];      /* the loop's notes sounding (bits per note would do; bytes are simpler) */
    /* ARP */
    uint8_t arp_step[PS_TRACKS], arp_cycle[PS_TRACKS], arp_vn[PS_TRACKS];
    int8_t arp_last[PS_TRACKS];
    uint32_t arp_next[PS_TRACKS];
    uint8_t arp_mut[PS_TRACKS][16];       /* this cycle's changes to the steps */
    /* HIT repeat */
    uint32_t hit_next[PS_TRACKS];
    /* DIALOG */
    uint8_t dlg_turn, dlg_step;
    int8_t dlg_ph[8];                     /* the phrase: scale degrees from the root */
    uint32_t dlg_next;
    /* modulation */
    int32_t lfo_v[PS_LFOS];               /* Q15 */
    uint32_t lfo_ph[PS_LFOS];
    int32_t lfo_sh[PS_LFOS], lfo_dr[PS_LFOS];
    int32_t mod[PS_TRACKS][MD_COUNT];     /* the matrix's sum for each track, Q15 of the full range */
    /* the room */
    uint16_t rv_w[RV_N];
    int32_t rv_lp[RV_N];
    int32_t rv_in[AB_BLOCK];
    /* the echo */
    uint32_t e_w, e_len;
    int32_t e_lpL, e_lpR, tone_l, tone_r;
    /* a track changing its pattern: every value glides from the old to the new */
    struct { inst_t from, to; uint32_t pos, step; } mph[PS_TRACKS];
    /* for the screen */
    volatile uint32_t peak;
} ps;

static uint32_t ps_rand(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return *s >> 8; }
static int32_t ps_sin(uint32_t ph) { uint32_t i = ph >> 22, fr = (ph >> 6) & 0xFFFFu; int32_t a = AB_SINE[i], b = AB_SINE[i + 1u]; return a + (((b - a) * (int32_t)fr) >> 16); }
static int32_t ps_cos(uint32_t ph) { return ps_sin(ph + 0x40000000u); }
static uint32_t ps_isqrt(uint32_t x) { uint32_t r = 0, b = 1u << 30; while (b > x) b >>= 2; while (b) { if (x >= r + b) { x -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return r; }

static uint32_t ps_pitch_inc(int32_t p)          /* 1/64 semitone from MIDI 0 -> phase increment */
{
    int32_t sh = 0;
    p = ps_clamp(p, 0, AB_PITCH_TOP + 767);
    while (p < AB_PITCH_TOP) { p += 768; sh++; }
    return AB_OCT_INC[p - AB_PITCH_TOP] >> sh;
}

/* the note a key plays in the scene's scale: the white keys walk the scale's degrees, black keys too (they are
 * degrees one further on), so every key is in key */
static int32_t ps_degree_note(int32_t deg)       /* scale degree from the root's C4 -> MIDI note */
{
    uint32_t n = SC_LEN[sc.scale % SC_N];
    int32_t o = deg >= 0 ? deg / (int32_t)n : -((-deg + (int32_t)n - 1) / (int32_t)n), d = deg - o * (int32_t)n;
    return 60 + sc.root % 12 + o * 12 + SC[sc.scale % SC_N][d];
}
static int32_t ps_snap(int32_t note)              /* a note to the nearest in the scale (down first) */
{
    int32_t k, best = note, bd = 99;
    for (k = 0; k < 12; k++) {
        int32_t c = note - k, rel = ((c - (int32_t)sc.root) % 12 + 12) % 12;
        uint32_t i;
        for (i = 0; i < SC_LEN[sc.scale % SC_N]; i++)
            if (SC[sc.scale % SC_N][i] == rel) { if (k < bd) { bd = k; best = c; } break; }
        if (bd == 0) break;
    }
    return best;
}
static int32_t ps_step_scale(int32_t note, int32_t steps)   /* a note moved by scale steps */
{
    int32_t n = ps_snap(note);
    while (steps > 0) { n++; while (ps_snap(n) != n) n++; steps--; }
    while (steps < 0) { n--; while (ps_snap(n) != n) n--; steps++; }
    return n;
}

/* ---------------------------------------------------------------- wavetables (made at the start) --- */
static void wt_frame(int16_t *o, const int16_t *amp, uint32_t nh, const int16_t *phs)   /* additive, normalised */
{
    int32_t acc[WT_N], pk = 1;
    uint32_t i, h;
    for (i = 0; i < WT_N; i++) acc[i] = 0;
    for (h = 1; h <= nh; h++) {
        int32_t a = amp[h - 1];
        if (!a) continue;
        for (i = 0; i < WT_N; i++)
            acc[i] += (a * ps_sin((uint32_t)(i * h) * (0x100000000ull / WT_N) + ((uint32_t)phs[h - 1] << 16))) >> 15;
    }
    for (i = 0; i < WT_N; i++) { int32_t a = acc[i] < 0 ? -acc[i] : acc[i]; if (a > pk) pk = a; }
    for (i = 0; i < WT_N; i++) o[i] = (int16_t)(acc[i] * 30000 / pk);
}
static void wt_make(void)
{
    int16_t amp[64], phs[64];
    uint32_t t, f, h, lim;
    uint32_t r = 12345u;
    for (t = 0; t < WT_TABLES; t++)
        for (lim = 0; lim < 2u; lim++)
            for (f = 0; f < WT_FR; f++) {
                uint32_t nh = lim ? 10u : 64u;
                int32_t m = (int32_t)(f * 32768u / (WT_FR - 1u));   /* the morph 0..1 Q15 */
                for (h = 1; h <= 64u; h++) {
                    int32_t a = 0, s = 1;
                    phs[h - 1] = 0;
                    switch (t) {
                    case 0: {                                      /* saw -> square */
                        int32_t saw = 32767 / (int32_t)h, sq = (h & 1u) ? 32767 / (int32_t)h : 0;
                        a = saw + (((sq - saw) * m) >> 15);
                        break; }
                    case 1:                                        /* harmonics coming in one by one */
                        a = h <= 1u + (uint32_t)(m * 24 >> 15) ? 32767 / (int32_t)(1u + h / 3u) : 0;
                        break;
                    case 2: {                                      /* vocal: formants moving a -> e -> i -> o -> u */
                        static const uint16_t F1[5] = {800, 400, 300, 450, 330}, F2[5] = {1150, 2000, 2300, 800, 700};
                        uint32_t k = (uint32_t)(m * 4 >> 15), kk = k < 4u ? k + 1u : 4u, fr = (uint32_t)((m * 4) & 32767);
                        int32_t f1 = (int32_t)(F1[k] + (((int32_t)F1[kk] - F1[k]) * (int32_t)fr >> 15));
                        int32_t f2 = (int32_t)(F2[k] + (((int32_t)F2[kk] - F2[k]) * (int32_t)fr >> 15));
                        int32_t hz = (int32_t)h * 130, d1 = hz - f1, d2 = hz - f2;   /* (a voice at ~130 Hz) */
                        a = 32767 / (int32_t)(1 + h / 2u);
                        a = (int32_t)(((int64_t)a * (1000000 / (1000 + (d1 * d1) / 40) + 600000 / (1000 + (d2 * d2) / 60))) >> 10);
                        break; }
                    case 3: {                                      /* glass: sparse high partials, brighter on */
                        static const uint8_t P[8] = {1, 3, 5, 8, 11, 13, 17, 21};
                        uint32_t k;
                        for (k = 0; k < 8u; k++) if (P[k] == h) a = 32767 >> (k * (7 - (m >> 13)) / 8u);
                        break; }
                    case 4:                                        /* organ drawbars: 1, 2, 3, 4, 6, 8 */
                        a = (h == 1u || h == 2u || h == 4u) ? 26000 : (h == 3u || h == 6u || h == 8u) ? (m >> 1) + 4000 : 0;
                        break;
                    case 5: {                                      /* pulse width sweep */
                        uint32_t pw = 4096u + (uint32_t)(m * 12 / 16);   /* (Q15 of a turn: 12 % .. 50 %) */
                        a = (int32_t)(((int64_t)ps_sin((uint32_t)(h * pw) << 16) * 2) / (int32_t)h);
                        if (a < 0) { a = -a; s = -1; }
                        break; }
                    case 6:                                        /* digital: random spectra, more of them on */
                        a = (ps_rand(&r) & 255u) < (uint32_t)(40 + (m >> 8)) ? (int32_t)(ps_rand(&r) & 0x3FFFu) * 2 / (int32_t)(1u + h / 4u) : 0;
                        break;
                    default:                                       /* brass: a rising spectral tilt */
                        a = (int32_t)(32767 / h * (uint32_t)(1 + (m >> 12)) / (1u + (h > 4u ? (h - 4u) * (uint32_t)(8 - (m >> 12)) / 4u : 0u)));
                        break;
                    }
                    if (h > nh) a = 0;
                    amp[h - 1] = (int16_t)ps_clamp(a * s, -32767, 32767);
                }
                wt_frame(ps_wt[t][lim][f], amp, 64, phs);
            }
}

/* ---------------------------------------------------------------- the matrix --- */
static int32_t mod_of(uint32_t tr, uint32_t d) { return ps.mod[tr][d]; }   /* Q15 of the target's range */
static void mod_block(void)
{
    uint32_t i, t, k;
    for (t = 0; t < PS_TRACKS; t++) for (k = 0; k < MD_COUNT; k++) ps.mod[t][k] = 0;
    for (i = 0; i < PS_SLOTS; i++) {
        const slot_t *s = &sc.slot[i];
        int32_t v, a = (int32_t)s->amt - 64;
        if (!a || s->dst >= MD_COUNT || s->src >= MS_COUNT) continue;
        if (s->src <= MS_LFO3) v = ps.lfo_v[s->src];
        else if (s->src <= MS_M4) v = (int32_t)sc.macro[s->src - MS_M1] * 258;   /* knobs: 0..1 (one side) */
        else continue;                                                        /* (per voice: below) */
        v = v * a / 64;
        for (t = 0; t < PS_TRACKS; t++) if (!s->track || s->track == t + 1u) ps.mod[t][s->dst] += v;
    }
}
static int32_t mod_voice(const voice_t *w, uint32_t d)   /* the per-voice sources: velocity, nearness, envelope */
{
    uint32_t i;
    int32_t sum = 0;
    for (i = 0; i < PS_SLOTS; i++) {
        const slot_t *s = &sc.slot[i];
        int32_t v, a = (int32_t)s->amt - 64;
        if (s->dst != d || !a || s->src < MS_VEL || (s->track && s->track != w->track + 1u)) continue;
        if (s->src == MS_VEL) v = w->vel * 258;
        else if (s->src == MS_NEAR) { int32_t dd = ps_clamp(w->d_cur >> 8, 0, 1000); v = 32767 - dd * 32; }
        else v = w->env >> 1;
        sum += v * a / 64;
    }
    return sum;
}

/* ---------------------------------------------------------------- voices --- */
static uint32_t rate_ticks(uint32_t r)            /* ARP / HIT rate 0..7 */
{
    static const uint8_t T[8] = {96, 72, 48, 32, 24, 16, 12, 8};   /* 1/4 1/4. 1/8 1/8T 1/16 1/16T 1/32 1/32T */
    return T[r & 7u];
}

static void path_start(voice_t *w, const inst_t *in, uint32_t n_of)   /* a new object's path */
{
    int32_t dist = 64 + (int32_t)in->dist * 50 + (mod_of(w->track, MD_DIST) >> 6);   /* Q8 metres: 0.25 .. 25 m */
    uint32_t r = ps_rand(&ps.rnd);
    int32_t side = (r & 1u) ? 1 : -1;
    int32_t spr = (int32_t)in->spread;
    int32_t a0 = (int32_t)((ps_rand(&ps.rnd) & 0xFFFFu) * (uint32_t)in->chaos / 128u);   /* random part of a turn */
    uint32_t spd = 8u + in->speed;                                  /* how fast */
    dist = ps_clamp(dist, 40, 7000);
    w->rnd = ps_rand(&ps.rnd);
    w->t = 0;
    w->sx = w->sy = 0;
    w->z = ((int32_t)in->height - 64) * 6;
    switch (in->path) {
    case PATH_PASS: {                                               /* a line in front, from one side to the other */
        int32_t far = 2600 + dist * 2, ang = (int32_t)((a0 - 0x8000) / 6);
        w->ax = -side * far; w->bx = side * far;
        w->ay = w->by = dist / 2 + 40;
        w->ay += (ps_sin((uint32_t)ang << 16) * far) >> 15;
        w->by -= (ps_sin((uint32_t)ang << 16) * far) >> 15;
        w->dur = (uint32_t)AB_FS * 40u / spd;                       /* fast: 0.3 s .. slow: 5 s */
        break; }
    case PATH_ORBIT:
        w->ax = w->ay = 0; w->bx = dist;
        w->ang = (int32_t)((ps_rand(&ps.rnd) & 0xFFFFu) + (n_of * 65536u / 3u));
        w->angv = side * (int32_t)(3000u + spd * spd * 10u);        /* turns a second, Q16: 0.05 .. 2.5 */
        w->dur = 0;
        break;
    case PATH_COME: case PATH_LEAVE: {
        uint32_t a = (uint32_t)(n_of * 21845u + (uint32_t)a0 + (uint32_t)(spr * 300 * side)) << 16;
        int32_t far = 6000, near = dist / 2 + 40;
        int32_t fx = (ps_sin(a) * far) >> 15, fy = (ps_cos(a) * far) >> 15, nx = (ps_sin(a) * near) >> 15, ny = (ps_cos(a) * near) >> 15;
        if (in->path == PATH_COME) { w->ax = fx; w->ay = fy; w->bx = nx; w->by = ny; }
        else { w->ax = nx; w->ay = ny; w->bx = fx; w->by = fy; }
        w->dur = (uint32_t)AB_FS * 60u / spd;
        break; }
    case PATH_BURST: {
        uint32_t a = ps_rand(&ps.rnd) << 8;
        w->ax = w->ay = 0;
        w->bx = (ps_sin(a) * (dist + 1500)) >> 15; w->by = (ps_cos(a) * (dist + 1500)) >> 15;
        w->dur = (uint32_t)AB_FS * 25u / spd;
        break; }
    case PATH_SWARM:
        w->ax = (int32_t)((ps_rand(&ps.rnd) & 1023u) - 512u) * spr / 64; w->ay = dist;
        w->dur = 0;
        break;
    case PATH_RISE:
        w->ax = side * spr * 8; w->ay = dist;
        w->dur = (uint32_t)AB_FS * 60u / spd;
        break;
    default: {                                                      /* STILL: placed, spread over the front */
        int32_t s = ((int32_t)(n_of % 3u) - 1) * spr * 300;
        uint32_t a = (uint32_t)(s + (int32_t)a0 / 4 + (int32_t)((int32_t)in->spread > 0 ? 0 : 0)) << 16;
        w->ax = (ps_sin(a) * dist) >> 15; w->ay = (ps_cos(a) * dist) >> 15;
        w->dur = 0;
        break; }
    }
}

static void path_step(voice_t *w, const inst_t *in, uint32_t n)   /* the object moved on by n samples */
{
    int32_t spdmod = mod_of(w->track, MD_SPEED);
    uint32_t dt = (uint32_t)ps_clamp((int32_t)n + (int32_t)((int64_t)n * spdmod >> 15) * 2, 0, (int32_t)n * 4);
    w->t += dt;
    switch (in->path) {
    case PATH_PASS: case PATH_COME: case PATH_LEAVE: case PATH_BURST: case PATH_RISE: {
        int32_t f = w->dur ? (int32_t)((uint64_t)ps_clamp((int32_t)w->t, 0, (int32_t)w->dur) * 32768u / w->dur) : 32768;
        if (in->path == PATH_COME) f = 32768 - (((32768 - f) * (32768 - f)) >> 15);        /* slowing as it nears */
        if (in->path == PATH_BURST) f = 32768 - (((32768 - f) * (32768 - f)) >> 15);
        w->x = w->ax + (((w->bx - w->ax) * f) >> 15);
        w->y = w->ay + (((w->by - w->ay) * f) >> 15);
        if (in->path == PATH_RISE) w->z = -1500 + ((3000 * f) >> 15);
        if (in->chaos) {                                            /* a wobble on the line */
            uint32_t p = (w->t >> 4) * (1u + (w->rnd & 7u)) + w->rnd;
            w->x += (ps_sin(p << 6) * in->chaos) >> 9;
            w->z += (ps_sin(p << 5) * in->chaos) >> 10;
        }
        if (in->path == PATH_PASS && w->t > w->dur && !w->rel) {
            if (in->role == ROLE_PAD || in->role == ROLE_LEAD) {      /* held: it turns and passes back, a little nearer or farther */
                int32_t t2 = w->ax; w->ax = w->bx; w->bx = t2;
                t2 = w->ay; w->ay = w->by; w->by = t2 + (int32_t)(ps_rand(&ps.rnd) % 600u) - 300;
                w->t = 0;
            } else w->rel = 1;                                          /* gone past: let it fade */
        }
        break; }
    case PATH_ORBIT: {
        int32_t r = w->bx + (mod_of(w->track, MD_DIST) >> 5), cy;
        w->ang += (int32_t)((int64_t)w->angv * (int32_t)dt / (int32_t)AB_FS);
        r = ps_clamp(r, 40, 7000);
        cy = r * (int32_t)in->spread / 128;                         /* SPREAD: the circle off centre (so it comes and goes) */
        w->x = (ps_sin((uint32_t)w->ang << 16) * r) >> 15;
        w->y = cy + ((ps_cos((uint32_t)w->ang << 16) * r) >> 15);
        if (in->chaos) w->z = (ps_sin((uint32_t)(w->ang * 3) << 16) * in->chaos) >> 8;
        break; }
    case PATH_SWARM: {
        uint32_t k = w->rnd;
        w->rnd = k * 1664525u + 1013904223u;
        w->sx += (int32_t)((w->rnd >> 20) & 255u) - 128; w->sy += (int32_t)((w->rnd >> 12) & 255u) - 128;
        w->sx = ps_clamp(w->sx, -900, 900) * 31 / 32; w->sy = ps_clamp(w->sy, -900, 900) * 31 / 32;
        w->x = w->ax + (w->sx * (int32_t)(in->speed + 16u) >> 6) + ((ps_sin(w->t * 40u) * (int32_t)in->spread) >> 7);
        w->y = w->ay + (w->sy * (int32_t)(in->speed + 16u) >> 6);
        break; }
    default:
        w->x = w->ax + (mod_of(w->track, MD_PAN) >> 4);
        w->y = w->ay;
        break;
    }
    {   /* the ears: distance, side, behind */
        int32_t x = w->x, y = w->y, z = w->z;
        uint32_t d2 = (uint32_t)((int64_t)x * x + (int64_t)y * y + (int64_t)z * z) >> 4;
        int32_t d = (int32_t)ps_isqrt(d2) * 4 + 1;                  /* metres Q8 */
        int32_t s, g, back, air;
        int32_t dop = (int32_t)sc.doppler;                         /* 0..127 */
        /* the delay of the distance: physical is AB_FS / 343 samples a metre; the knob scales it (Doppler less) */
        int32_t dl = (int32_t)(((int64_t)d * (AB_FS / 343u) * dop) >> 7);   /* samples Q8 */
        w->d_to = ps_clamp(dl, 0, (int32_t)(PS_DL - 64u) << 8);
        s = d > 8 ? (int32_t)(((int64_t)x << 15) / d) : 0;          /* sin of the side, Q15 */
        s = ps_clamp(s + mod_of(w->track, MD_PAN) / 2, -32767, 32767);
        back = y < 0 ? (int32_t)(((int64_t)-y << 15) / d) : 0;
        /* level with distance: 1 at 1 m, 1/d further, a little more close up */
        g = d <= 256 ? 32767 : (int32_t)((32767LL * 256) / d);
        {
            uint32_t p = (uint32_t)((s + 32768) >> 1);             /* 0 left .. 32767 right */
            int32_t gl = ps_sin((uint32_t)(32767 - (int32_t)p) * 32768u), gr;   /* sin(0..90 deg): equal power */
            gr = ps_sin(p * 32768u);
            w->gl_to = (gl * g) >> 15;
            w->gr_to = (gr * g) >> 15;
        }
        w->itd_to = s * 27 / 32768;                                 /* up to ~27 samples (0.6 ms) */
        /* the air: farther, duller; behind, a little duller still; below, darker */
        air = 32767 - ps_clamp(d * 3, 0, 26000);
        air = air * (32768 - back / 3) >> 15;
        if (z < 0) air = air * (32768 + ps_clamp(z * 4, -12000, 0)) >> 15;
        w->air = ps_clamp(air, 2500, 32767);
    }
}

static void voice_on(uint32_t tr, int32_t note, uint32_t vel, uint32_t n_of)
{
    const inst_t *in = &sc.t[tr];
    voice_t *w = 0;
    uint32_t i, oldest = 0;
    uint32_t mono = in->role == ROLE_LEAD;
    if (mono)
        for (i = 0; i < PS_VOICES; i++)
            if (ps.v[i].on && ps.v[i].track == tr && ps.v[i].mono) {   /* the lead glides to the new note */
                w = &ps.v[i];
                w->pitch_to = note * 64;
                w->note = (uint8_t)note;
                if (w->rel) { w->rel = 0; w->stage = 0; }
                return;
            }
    {
        uint32_t act = 0;
        for (i = 0; i < PS_VOICES; i++) act += ps.v[i].on;
        if (act < ps.vmax) for (i = 0; i < PS_VOICES; i++) if (!ps.v[i].on) { w = &ps.v[i]; break; }
    }
    {   /* a hit or an arp keeps to a few voices of its own: its oldest is taken, not the pad's long notes */
        uint32_t cap = in->role == ROLE_HIT ? 3u : in->role == ROLE_ARP ? 4u : PS_VOICES, mine = 0, best = 0xFFFFFFFFu;
        for (i = 0; i < PS_VOICES; i++) if (ps.v[i].on && ps.v[i].track == tr) mine++;
        if (mine >= cap) {
            for (i = 0; i < PS_VOICES; i++) if (ps.v[i].on && ps.v[i].track == tr && ps.v[i].age < best) { best = ps.v[i].age; oldest = i; }
            w = &ps.v[oldest];
        }
    }
    if (!w) {   /* none free: a released one, the oldest; then a hit's or an arp's; a held pad or lead note the last */
        uint32_t best = 0xFFFFFFFFu;
        for (i = 0; i < PS_VOICES; i++) {
            uint32_t r = sc.t[ps.v[i].track].role;
            uint32_t a = (ps.v[i].age & 0x3FFFFFFFu) + (ps.v[i].rel ? 0u : (r == ROLE_HIT || r == ROLE_ARP || ps.v[i].track == tr) ? 0x40000000u : 0x80000000u);
            if (a < best) { best = a; oldest = i; }
        }
        w = &ps.v[oldest];
    }
    {
        uint16_t dw = w->dw;
        uint32_t k;
        for (k = 0; k < sizeof *w; k++) ((uint8_t *)w)[k] = 0;
        w->dw = dw;
        for (k = 0; k < PS_DL; k++) ps_dl[w - ps.v][k] = 0;
    }
    w->on = 1; w->track = (uint8_t)tr; w->note = (uint8_t)note; w->vel = (uint8_t)vel; w->mono = (uint8_t)mono;
    w->pitch = w->pitch_to = note * 64;
    w->age = ++ps.age;
    for (i = 0; i < 3u; i++) w->ph[i] = ps_rand(&ps.rnd) << 8;
    if (in->src == SRC_PLUCK) {                                    /* the string: a burst of noise, as long as a turn */
        int16_t *ks = ps_ks[w - ps.v];
        uint32_t inc = ps_pitch_inc(w->pitch + ((int32_t)in->oct - 2) * 768), len = inc ? (uint32_t)(0x100000000ull / inc) : 200u;
        if (len >= PS_KS) len = PS_KS - 1u;
        if (len < 8u) len = 8u;
        w->ks_len = (uint16_t)len;
        for (i = 0; i < len; i++) ks[i] = (int16_t)(((int32_t)(ps_rand(&ps.rnd) & 0xFFFFu) - 32768) * (int32_t)(64 + in->tone / 2) >> 7);
    }
    path_start(w, in, n_of);
    path_step(w, in, 0);
    w->d_cur = w->d_to; w->gl = w->gl_to; w->gr = w->gr_to; w->itd = w->itd_to;
    w->air_lp[0] = w->air_lp[1] = 0;
    ps.note = (uint8_t)note; ps.gate = 1;
}
static void voice_off(uint32_t tr, int32_t note)
{
    uint32_t i;
    for (i = 0; i < PS_VOICES; i++)
        if (ps.v[i].on && ps.v[i].track == tr && !ps.v[i].rel && (ps.v[i].note == note || note < 0) && sc.t[tr].role != ROLE_HIT)
            ps.v[i].rel = 1, ps.v[i].stage = 3;
}

/* one voice's block: source -> filter -> envelope -> its distance line -> the two ears */
static void voice_render(voice_t *w, int32_t *L, int32_t *R, uint32_t n)
{
    const inst_t *in = &sc.t[w->track];
    uint32_t i, u, nu = ps_clamp(in->unison, 1, ps.unimax);
    int16_t *dl = ps_dl[w - ps.v];
    int32_t pm = mod_of(w->track, MD_PITCH) + mod_voice(w, MD_PITCH);
    int32_t pitch;
    uint32_t inc[3], inc2;
    int32_t det = (int32_t)in->detune + (mod_of(w->track, MD_DETUNE) >> 8);
    int32_t morph = ps_clamp((int32_t)in->morph * 256 + mod_of(w->track, MD_MORPH) + mod_voice(w, MD_MORPH), 0, 32767);
    int32_t tone = ps_clamp((int32_t)in->tone * 256 + mod_of(w->track, MD_TONE) + mod_voice(w, MD_TONE), 0, 32767);
    int32_t lvl = ps_clamp((int32_t)in->level * 256 + mod_of(w->track, MD_LEVEL) + mod_voice(w, MD_LEVEL), 0, 32767);
    if (in->role == ROLE_HIT) lvl *= 2;   /* a hit is short: twice as loud to sit with the long sounds */
    int32_t cutk, f;
    uint32_t fr = (uint32_t)morph * (WT_FR - 1u), fi = fr >> 15, ff = (fr & 32767u) >> 7;
    const int16_t *t0, *t1;
    uint32_t lim;
    int32_t atk = (int32_t)AB_ENV_STEP[127 - (in->atk & 127)], dec = (int32_t)AB_ENV_STEP[127 - (in->dec & 127)] / 4 + 1;
    int32_t rel = (int32_t)AB_ENV_STEP[127 - (in->rel & 127)] / 4 + 1, sus = (int32_t)in->sus * 516;
    int32_t dg, dgl, dgr, ditd;
    /* glide */
    if (w->pitch != w->pitch_to) {
        int32_t g = in->glide ? (int32_t)(1 + (127 - in->glide) / 4) : 1 << 20, d = w->pitch_to - w->pitch;
        d = d > 0 ? (d < g ? d : g) : (d > -g ? d : -g);
        w->pitch += d;
    }
    pitch = w->pitch + ((int32_t)in->oct - 2) * 768 + (pm >> 6);   /* (pitch mod: +-512 = +-8 semitones) */
    for (u = 0; u < nu; u++) inc[u] = ps_pitch_inc(pitch + (u == 0 ? 0 : (u == 1 ? det : -det)) * (nu > 1u ? 1 : 0));
    inc2 = (uint32_t)(((uint64_t)inc[0] * (1u + in->ratio)) >> 1);   /* FM: ratio 0.5 .. 8 */
    lim = inc[0] > 0x01800000u;                                     /* high notes: the smoother table */
    t0 = ps_wt[in->table % WT_TABLES][lim][fi];
    t1 = ps_wt[in->table % WT_TABLES][lim][fi + 1u < WT_FR ? fi + 1u : fi];
    /* the filter: cutoff index 0..128 (Q8), its envelope, the matrix */
    cutk = (int32_t)in->cut * 256 + ((w->fenv * (int32_t)in->fenv) >> 8) / 32 + ((mod_of(w->track, MD_CUT) + mod_voice(w, MD_CUT)) >> 7);
    cutk = ps_clamp(cutk, 0, 127 * 256);
    f = AB_CUT_F[cutk >> 8] + (((AB_CUT_F[(cutk >> 8) + 1] - AB_CUT_F[cutk >> 8]) * (cutk & 255)) >> 8);
    /* the space: ramp this block's distance, gains, ITD */
    path_step(w, in, n);
    dg = (w->d_to - w->d_cur) / (int32_t)n; dgl = (w->gl_to - w->gl) / (int32_t)n; dgr = (w->gr_to - w->gr) / (int32_t)n;
    ditd = (w->itd_to - w->itd) / (int32_t)n;
    for (i = 0; i < n; i++) {
        int32_t s = 0, e;
        /* the envelope */
        switch (w->stage) {
        case 0: w->env += atk >> 6; if (w->env >= 65536) { w->env = 65536; w->stage = 1; } break;
        case 1: w->env -= ((w->env - sus * 2) * dec) >> 22; if (w->env <= sus * 2 + 64) w->stage = 2; break;
        case 2: break;
        default: w->env -= (w->env * (w->fast ? 400000 : rel) >> 22) + 1; if (w->env <= 0) { w->env = 0; w->on = 0; } break;
        }
        if (in->role == ROLE_HIT && w->stage == 2) w->stage = 3;    /* a hit has no sustain */
        if (w->rel && w->stage < 3) w->stage = 3;
        w->fenv = w->env;
        e = w->env;
        switch (in->src) {
        case SRC_WT:
            for (u = 0; u < nu; u++) {
                uint32_t p = w->ph[u], k = p >> 24, fp = (p >> 8) & 0xFFFFu;
                int32_t a0 = t0[k] + (((t0[(k + 1u) & 255u] - t0[k]) * (int32_t)fp) >> 16);
                int32_t a1 = t1[k] + (((t1[(k + 1u) & 255u] - t1[k]) * (int32_t)fp) >> 16);
                s += a0 + (((a1 - a0) * (int32_t)ff) >> 8);
                w->ph[u] = p + inc[u];
            }
            s = s / (int32_t)nu;
            break;
        case SRC_FM: {
            int32_t m = ps_sin(w->ph2[0]);
            w->ph2[0] += inc2;
            for (u = 0; u < nu; u++) {
                s += ps_sin(w->ph[u] + (uint32_t)((m * (tone >> 4)) << 3) * (uint32_t)((w->env >> 10) + 8) / 72u);
                w->ph[u] += inc[u];
            }
            s = s / (int32_t)nu;
            break; }
        case SRC_PLUCK: {
            int16_t *ks = ps_ks[w - ps.v];
            uint32_t r = w->ks_w, r2 = r + 1u >= w->ks_len ? 0u : r + 1u;
            int32_t y = (ks[r] + ks[r2]) >> 1;
            int32_t damp = 32700 - (int32_t)(127 - (tone >> 8)) * 3;
            w->ks_lp += ((y - w->ks_lp) * (12000 + (tone >> 1))) >> 15;
            ks[r] = (int16_t)((w->ks_lp * damp) >> 15);
            w->ks_w = (uint16_t)r2;
            s = y;
            break; }
        case SRC_BELL: {                                            /* three struck modes, inharmonic */
            static const uint16_t RAT[3] = {256, 701, 1300};       /* 1, 2.74, 5.08 (Q8) */
            for (u = 0; u < 3u; u++) {
                uint32_t pi = (uint32_t)(((uint64_t)inc[0] * RAT[u]) >> 8);
                int32_t a = u == 0 ? 32767 : (u == 1 ? (tone >> 1) + 6000 : tone >> 2);
                int32_t dk = u == 0 ? 0 : (int32_t)u * 4;
                s += (ps_sin(w->ph[u]) * a) >> 15;
                w->ph[u] += pi;
                (void)dk;
            }
            s = s * 2 / 3;
            /* the higher modes die sooner: shaped by the envelope squared */
            break; }
        case SRC_NOISE: {                                           /* coloured noise; a crackle that thickens into a hum */
            int32_t wn = (int32_t)(ps_rand(&w->rnd) & 0xFFFFu) - 32768, cr;
            uint32_t dens = (uint32_t)(tone >> 7);                  /* 0..255 */
            cr = ((ps_rand(&w->rnd) & 1023u) < (dens >> 2)) ? wn * 3 : 0;   /* crackle: rare loud ticks */
            w->nz_lp += ((wn - w->nz_lp) * 9000) >> 15;
            s = (w->nz_lp + cr) >> 1;
            if (dens > 128u) {                                      /* past the middle: a hum at the note grows in */
                int32_t hum = ps_sin(w->ph[0]) + (ps_sin(w->ph[0] * 2u) >> 1) + (ps_sin(w->ph[0] * 3u) >> 2);
                w->ph[0] += inc[0];
                s = s * (int32_t)(256u - (dens - 128u) * 2u) / 256 + hum * (int32_t)(dens - 128u) / 192;
            }
            break; }
        default: {                                                  /* ENGINE: firing pulses at the note, rough */
            uint32_t p = w->ph[0];
            int32_t fire = ps_sin(p) + (ps_sin(p * 2u) >> 1) + (ps_sin(p * 3u) * 2 >> 2) + (ps_sin(p * 4u) >> 2) + (ps_sin(p * 6u) >> 3);
            int32_t rough = (int32_t)(ps_rand(&w->rnd) & 0x3FFFu) - 8192;
            int32_t cyc = ps_sin(p >> 1);                           /* every other firing a little different */
            w->ph[0] = p + inc[0];
            w->ph[1] += inc[0] + (inc[0] >> 7);                     /* a second cylinder bank, beating */
            fire += ps_sin(w->ph[1]) >> 1;
            s = (fire * 2 / 5) + ((rough * (tone >> 8)) >> 7) + ((fire * cyc) >> 17) * (tone >> 9);
            break; }
        }
        /* the filter (SVF low pass, resonance) */
        {
            int32_t q = 32767 - (int32_t)in->res * 240, hp = s - w->lp - ((w->bp * q) >> 15);
            w->lp += (f * w->bp) >> 14;
            w->bp += (f * hp) >> 14;
            w->bp = ps_clamp(w->bp, -90000, 90000);
            s = w->lp;
        }
        if (in->src == SRC_BELL) e = (int32_t)(((int64_t)e * e) >> 16);
        s = (int32_t)(((int64_t)s * e) >> 16);
        s = (int32_t)(((int64_t)s * lvl) >> 15);
        s = (s * (64 + (int32_t)w->vel / 2)) >> 7;
        /* into its distance line, out at the two ears */
        dl[w->dw] = (int16_t)ps_clamp(s, -32767, 32767);
        {
            int32_t base = w->d_cur, tl = base + (w->itd < 0 ? 0 : w->itd * 256), tr = base + (w->itd > 0 ? 0 : -w->itd * 256);
            uint32_t pl = (uint32_t)(w->dw - (uint32_t)(tl >> 8)) & (PS_DL - 1u), pr = (uint32_t)(w->dw - (uint32_t)(tr >> 8)) & (PS_DL - 1u);
            int32_t fl = tl & 255, frr = tr & 255;
            int32_t yl = dl[pl] + (((dl[(pl - 1u) & (PS_DL - 1u)] - dl[pl]) * fl) >> 8);
            int32_t yr = dl[pr] + (((dl[(pr - 1u) & (PS_DL - 1u)] - dl[pr]) * frr) >> 8);
            w->air_lp[0] += ((yl - w->air_lp[0]) * w->air) >> 15;
            w->air_lp[1] += ((yr - w->air_lp[1]) * w->air) >> 15;
            L[i] += (w->air_lp[0] * w->gl) >> 15;
            R[i] += (w->air_lp[1] * w->gr) >> 15;
            ps.rv_in[i] += (((w->air_lp[0] + w->air_lp[1]) >> 1) * (int32_t)ps_clamp((int32_t)in->room * 256 + mod_of(w->track, MD_ROOM), 0, 32767) >> 16)
                           + ((w->air_lp[0] * (int32_t)(32767 - ps_clamp(w->gl + w->gr, 0, 32767))) >> 17);   /* far: more room */
        }
        w->dw = (uint16_t)((w->dw + 1u) & (PS_DL - 1u));
        w->d_cur += dg; w->gl += dgl; w->gr += dgr; w->itd += ditd;
        if (!w->on) break;
    }
    w->d_cur = w->d_to; w->gl = w->gl_to; w->gr = w->gr_to;
}

/* ---------------------------------------------------------------- the room --- */
static void room_render(int32_t *L, int32_t *R, uint32_t n)
{
    static const uint16_t FB[ROOM_COUNT] = {12000, 22000, 28500, 27000, 30500};   /* feedback by room */
    static const uint16_t DMP[ROOM_COUNT] = {9000, 14000, 26000, 12000, 8000};    /* brightness kept */
    uint32_t i, k, rt = sc.roomtype % ROOM_COUNT;
    int32_t fb = (int32_t)FB[rt] + ((int32_t)sc.size - 64) * 30;
    int32_t rg = (int32_t)sc.fx[FX_RMIX] * 160;                 /* 64: the room about -10 dB under a dry sound sent at 30 */
    fb = ps_clamp(fb, 4000, 31500);
    for (i = 0; i < n; i++) {
        int32_t y[RV_N], s = ps.rv_in[i] >> 1, o;
        for (k = 0; k < RV_N; k++) {
            uint32_t len = (uint32_t)RV_LEN[k] * (uint32_t)(48 + (sc.size >> 1)) / 112u;
            uint32_t r = (ps.rv_w[k] + 4096u - (len < 4000u ? len : 4000u)) & 4095u;
            y[k] = ps_rv[k][r];
            ps.rv_lp[k] += ((y[k] - ps.rv_lp[k]) * (int32_t)DMP[rt]) >> 15;
            y[k] = ps.rv_lp[k];
        }
        {   /* a Hadamard mix of the four, back in */
            int32_t a = y[0] + y[1], b = y[0] - y[1], c = y[2] + y[3], d = y[2] - y[3];
            int32_t m0 = (a + c) >> 1, m1 = (b + d) >> 1, m2 = (a - c) >> 1, m3 = (b - d) >> 1;
            int32_t m[RV_N] = {m0, m1, m2, m3};
            for (k = 0; k < RV_N; k++) {
                ps_rv[k][ps.rv_w[k]] = (int16_t)ps_clamp(s + ((m[k] * fb) >> 15), -32767, 32767);
                ps.rv_w[k] = (uint16_t)((ps.rv_w[k] + 1u) & 4095u);
            }
        }
        o = (y[0] + y[2]) >> 1;
        L[i] += (o * rg) >> 15;                                      /* ROOM MIX: 64 as built */
        R[i] += (((y[1] + y[3]) >> 1) * rg) >> 15;
        ps.rv_in[i] = 0;
    }
}

static volatile uint32_t audio_cpu_q8;   /* (abyss.c's: the audio interrupt's CPU share, % Q8; 0 on the computer) */

/* ---------------------------------------------------------------- the effects: drive and a ping-pong echo --- */
static const uint16_t ECHO_Q[8] = {24, 32, 36, 48, 64, 72, 96, 144};   /* in ticks: 1/16, 1/8T, 3/32, 1/8, 1/4T, 3/16, 1/4, 3/8 */
static const char *const ECHO_NAME[8] = {"1/16", "1/8T", "3/32", "1/8", "1/4T", "3/16", "1/4", "3/8"};
static int32_t soft(int32_t x)                      /* a soft clip around +-32767: x - x^3/3 shape */
{
    int32_t a = x < 0 ? -x : x, y;
    if (a >= 49151) return x < 0 ? -32767 : 32767;
    y = a - (int32_t)(((int64_t)a * a / 49151 * a) / 147453);
    return x < 0 ? -y : y;
}
static void fx_render(int32_t *L, int32_t *R, uint32_t n)
{
    uint32_t i, want = (uint32_t)ECHO_Q[sc.fx[FX_ECHO] & 7u] * 60u * AB_FS / (TPB * (sc.bpm ? sc.bpm : 120u));
    int32_t drv = sc.fx[FX_DRIVE], fb = (int32_t)sc.fx[FX_FEED] * 220, mix = (int32_t)sc.fx[FX_EMIX] * 258;
    int32_t tone = 3000 + (int32_t)sc.fx[FX_TONE] * 233;
    if (want > PS_ECHO - 1u) want = PS_ECHO - 1u;
    for (i = 0; i < n; i++) {
        int32_t l = L[i], r = R[i];
        if (ps.e_len != want) ps.e_len += ps.e_len < want ? 1u : (uint32_t)-1;   /* a tempo change slides, no click */
        if (drv) {                                                  /* the drive: up, then rounded off */
            int32_t g = 32768 + drv * 900;
            l = soft((int32_t)(((int64_t)l * g) >> 15)); r = soft((int32_t)(((int64_t)r * g) >> 15));
            l = (int32_t)(((int64_t)l * (32768 - drv * 120)) >> 15); r = (int32_t)(((int64_t)r * (32768 - drv * 120)) >> 15);
        }
        if (mix) {
            uint32_t rd = (ps.e_w + PS_ECHO - (ps.e_len ? ps.e_len : 1u)) % PS_ECHO;
            int32_t el = ps_eL[rd], er = ps_eR[rd];
            ps.e_lpL += ((el - ps.e_lpL) * 20000) >> 15; ps.e_lpR += ((er - ps.e_lpR) * 20000) >> 15;
            /* ping-pong: the left comes back on the right */
            ps_eL[ps.e_w] = (int16_t)ps_clamp((l >> 1) + ((ps.e_lpR * fb) >> 15), -32767, 32767);
            ps_eR[ps.e_w] = (int16_t)ps_clamp((r >> 1) + ((ps.e_lpL * fb) >> 15), -32767, 32767);
            l += (el * mix) >> 15; r += (er * mix) >> 15;
            ps.rv_in[i] += (el + er) >> 3;                           /* the echoes into the room too */
        }
        ps.e_w = (ps.e_w + 1u) % PS_ECHO;
        ps.tone_l += (int32_t)(((int64_t)(l - ps.tone_l) * tone) >> 15); ps.tone_r += (int32_t)(((int64_t)(r - ps.tone_r) * tone) >> 15);
        L[i] = sc.fx[FX_TONE] >= 127 ? l : ps.tone_l; R[i] = sc.fx[FX_TONE] >= 127 ? r : ps.tone_r;
    }
}

/* a track's pattern changing: the values glide, the switches turn halfway with the level dipped there */
#define MPH_DISC ((1u << 0) | (1u << 1) | (1u << 2) | (1u << 6) | (1u << 11) | (1u << 16) | (1u << 25) | (1u << 28) | (1u << 29))
static void morph_block(void)
{
    uint32_t tr, b;
    for (tr = 0; tr < PS_TRACKS; tr++) {
        uint8_t *dst = (uint8_t *)&sc.t[tr];
        const uint8_t *a = (const uint8_t *)&ps.mph[tr].from, *z = (const uint8_t *)&ps.mph[tr].to;
        uint32_t pos, disc = 0;
        int32_t dip;
        if (!ps.mph[tr].step) continue;
        pos = ps.mph[tr].pos + ps.mph[tr].step;
        if (pos >= 65536u) { pos = 65536u; ps.mph[tr].step = 0; }
        ps.mph[tr].pos = pos;
        for (b = 0; b < 30u; b++) if (((MPH_DISC >> b) & 1u) && a[b] != z[b]) disc = 1;
        for (b = 0; b < 30u; b++) {
            if ((MPH_DISC >> b) & 1u) dst[b] = pos >= 32768u ? z[b] : a[b];
            else dst[b] = (uint8_t)((int32_t)a[b] + (((int32_t)z[b] - (int32_t)a[b]) * (int32_t)pos >> 16));
        }
        if (disc) {                                                 /* down to a quarter at the switch, back up */
            dip = (int32_t)(pos > 32768u ? pos - 32768u : 32768u - pos);
            dip = 8192 + dip * 3 / 4;
            dst[22] = (uint8_t)((int32_t)dst[22] * dip >> 15);
        }
    }
}
static void ps_morph(uint32_t tr, const inst_t *to, uint32_t ms)    /* from the main loop: start gliding track tr to *to */
{
    uint32_t blocks = ms * (AB_FS / AB_BLOCK) / 1000u + 1u;
    ps.mph[tr].step = 0;
    ps.mph[tr].from = sc.t[tr];
    ps.mph[tr].to = *to;
    ps.mph[tr].pos = 0;
    ps.mph[tr].step = 65536u / blocks + 1u;
}

/* ---------------------------------------------------------------- the music: roles, modes, loops --- */
static uint32_t track_live(uint32_t tr) { return sc.t[tr].on && !((ps.mute >> tr) & 1u); }
static uint32_t track_plays_keys(uint32_t tr)       /* does this track answer the keys now */
{
    if (!track_live(tr)) return 0;
    if (sc.mode == MODE_REC) return tr == ps.sel;
    if (sc.mode == MODE_DIALOG) return tr != 0u && tr != sc.pair % PS_TRACKS;   /* (the pair talks; the rest plays) */
    return 1;
}
static void chord_on(uint32_t tr, int32_t note, uint32_t vel)   /* PAD: the key and its chord in the scale */
{
    static const int8_t CH[5][4] = {{0, 2, 4, 99}, {0, 2, 4, 6}, {0, 3, 4, 99}, {0, 4, 7, 99}, {0, 2, 4, 7}};
    uint32_t k, c = sc.t[tr].chord % 5u, n = 0;
    for (k = 0; k < 4u; k++) if (CH[c][k] != 99) voice_on(tr, ps_step_scale(note, CH[c][k]), vel, n++);
}
static void chord_off(uint32_t tr, int32_t note)
{
    static const int8_t CH[5][4] = {{0, 2, 4, 99}, {0, 2, 4, 6}, {0, 3, 4, 99}, {0, 4, 7, 99}, {0, 2, 4, 7}};
    uint32_t k, c = sc.t[tr].chord % 5u;
    for (k = 0; k < 4u; k++) if (CH[c][k] != 99) voice_off(tr, ps_step_scale(note, CH[c][k]));
}
static void role_on(uint32_t tr, int32_t note, uint32_t vel)
{
    switch (sc.t[tr].role) {
    case ROLE_PAD: chord_on(tr, note, vel); break;
    case ROLE_LEAD: case ROLE_HIT: voice_on(tr, note, vel, 0); break;
    default: break;                                  /* ARP: the clock plays it */
    }
}
static void role_off(uint32_t tr, int32_t note)
{
    if (sc.t[tr].role == ROLE_PAD) chord_off(tr, note);
    else if (sc.t[tr].role == ROLE_LEAD) {           /* the lead: back to a note still held, else let go */
        if (ps.nheld) { voice_on(tr, ps.held[ps.nheld - 1u], ps.held_vel, 0); }
        else voice_off(tr, -1);
    }
}

/* the keys (MIDI notes in the scale, already mapped) */
static void loop_add(uint32_t tr, int32_t note, uint32_t vel, uint32_t on);
static void ps_key(int32_t note, uint32_t vel, uint32_t down)
{
    uint32_t tr, i;
    if (down) {
        if (ps.nheld < 16u) ps.held[ps.nheld++] = (uint8_t)note;
        ps.held_vel = (uint8_t)vel;
        if (sc.mode == MODE_DIALOG && ps.nheld == 1u) { ps.dlg_turn = 0; ps.dlg_step = 0; ps.dlg_next = ps.tick; ps.dlg_ph[0] = 99; }
    } else {
        for (i = 0; i < ps.nheld; i++) if (ps.held[i] == note) { ps.held[i] = ps.held[--ps.nheld]; break; }
    }
    for (tr = 0; tr < PS_TRACKS; tr++) {
        if (!track_plays_keys(tr)) continue;
        if (down) role_on(tr, note, vel); else role_off(tr, note);
        if (sc.mode == MODE_REC && ps.rec && ps.playing) loop_add(tr, note, vel, down);
        if (down && sc.t[tr].role == ROLE_ARP && ps.nheld == 1u) { ps.arp_step[tr] = 0; ps.arp_next[tr] = ps.tick; }
        if (down && sc.t[tr].role == ROLE_HIT) ps.hit_next[tr] = ps.tick + rate_ticks(sc.t[tr].rate);
    }
}

/* loops: notes with their tick and length in the loop of `bars` */
static uint32_t loop_ticks(void) { return (uint32_t)(ps.bars ? ps.bars : 1u) * 4u * TPB; }
static void loop_add(uint32_t tr, int32_t note, uint32_t vel, uint32_t on)
{
    uint32_t i, t = ps.tick % loop_ticks();
    if (on) {
        if (ps.loop_n[tr] >= PS_LOOP_EV) return;
        i = ps.loop_n[tr]++;
        ps.loop[tr][i].on = 1; ps.loop[tr][i].note = (uint8_t)note; ps.loop[tr][i].vel = (uint8_t)vel;
        ps.loop[tr][i].tick = (uint16_t)t; ps.loop[tr][i].len = 0xFFFFu;
    } else
        for (i = 0; i < ps.loop_n[tr]; i++)
            if (ps.loop[tr][i].note == note && ps.loop[tr][i].len == 0xFFFFu) {
                uint32_t d = (t + loop_ticks() - ps.loop[tr][i].tick) % loop_ticks();
                ps.loop[tr][i].len = (uint16_t)(d ? d : 6u);
            }
}
static void loop_clear(uint32_t tr) { ps.loop_n[tr] = 0; voice_off(tr, -1); }

/* the ARP's held notes: the keys, or (playing a loop) the notes the loop holds now */
static uint32_t arp_pool(uint32_t tr, int32_t *o)
{
    uint32_t n = 0, i;
    for (i = 0; i < ps.nheld && n < 16u; i++) if (track_plays_keys(tr)) o[n++] = ps.held[i];
    for (i = 0; i < 128u && n < 16u; i++) if (ps.loop_on[tr][i]) o[n++] = (int32_t)i;
    for (i = 1; i < n; i++) { int32_t v = o[i]; uint32_t j = i; while (j && o[j - 1u] > v) { o[j] = o[j - 1u]; j--; } o[j] = v; }
    return n;
}
static void arp_tick(uint32_t tr)
{
    const inst_t *in = &sc.t[tr];
    int32_t pool[16];
    uint32_t n = arp_pool(tr, pool), len, st;
    int32_t note;
    if (!n) { ps.arp_step[tr] = 0; return; }
    len = n * 2u > 16u ? 16u : n * 2u;              /* the pattern: up through the notes, then an octave up */
    st = ps.arp_step[tr] % len;
    if (st == 0u) {                                  /* a new cycle: the drift grows then comes back (every 8) */
        uint32_t c = ps.arp_cycle[tr]++ & 7u, k, amount = (c < 4u ? c : 8u - c) * in->live / 4u;
        for (k = 0; k < 16u; k++) ps.arp_mut[tr][k] = (ps_rand(&ps.rnd) & 127u) < amount ? (uint8_t)(1u + (ps_rand(&ps.rnd) & 3u)) : 0u;
    }
    note = pool[st % n] + (st >= n ? 12 : 0);
    switch (ps.arp_mut[tr][st]) {                    /* the drift: a rest, a step up, a step down, an octave */
    case 1: ps.arp_step[tr]++; return;
    case 2: note = ps_step_scale(note, 1); break;
    case 3: note = ps_step_scale(note, -1); break;
    case 4: note += 12; break;
    default: break;
    }
    if (ps.arp_last[tr] >= 0) voice_off(tr, ps.arp_last[tr]);
    voice_on(tr, note, ps.held_vel ? ps.held_vel : 100u, st);
    ps.arp_last[tr] = (int8_t)note;
    ps.arp_vn[tr] = (uint8_t)(rate_ticks(in->rate) * (uint32_t)(10 + in->gate) / 137u);   /* (gate: ticks until off) */
    ps.arp_step[tr]++;
}

/* DIALOG: the first track says a phrase around the note held, the pair answers it its way, in its range */
static void dialog_tick(void)
{
    uint32_t a = 0, b = sc.pair % PS_TRACKS, tr, k;
    int32_t root;
    if (!ps.nheld) return;
    if (b == a) b = 1;
    root = ps.held[0];
    if (ps.dlg_ph[0] == 99) {                         /* a new phrase: a walk on the scale */
        int32_t d = 0;
        for (k = 0; k < 4u; k++) { ps.dlg_ph[k] = (int8_t)d; d += (int32_t)(ps_rand(&ps.rnd) % 5u) - 2; }
    }
    tr = ps.dlg_turn ? b : a;
    if (track_live(tr)) {
        int32_t deg = ps.dlg_ph[ps.dlg_step & 3u];
        if (ps.dlg_turn) deg = -deg + (int32_t)(ps_rand(&ps.rnd) % 3u) - 1;   /* the answer: turned over, a little changed */
        voice_off(tr, -1);
        voice_on(tr, ps_step_scale(root, deg), ps.held_vel, ps.dlg_step);
    }
    if (++ps.dlg_step >= 4u) {
        ps.dlg_step = 0;
        if (ps.dlg_turn) ps.dlg_ph[0] = 99;          /* after the answer: a new question */
        ps.dlg_turn ^= 1u;
    }
}

static void clock_block(uint32_t n)
{
    uint32_t inc = (uint32_t)sc.bpm * TPB * 65536u / (60u * AB_FS) * n, t, tr, k;
    ps.tick_q16 += inc;
    t = ps.tick_q16 >> 16;
    while (ps.tick != t) {
        ps.tick++;
        for (tr = 0; tr < PS_TRACKS; tr++) {
            const inst_t *in = &sc.t[tr];
            if (!track_live(tr)) continue;
            if (in->role == ROLE_ARP && (int32_t)(ps.tick - ps.arp_next[tr]) >= 0) {
                ps.arp_next[tr] = ps.tick + rate_ticks(in->rate);
                arp_tick(tr);
            }
            if (in->role == ROLE_ARP && ps.arp_vn[tr] && !--ps.arp_vn[tr] && ps.arp_last[tr] >= 0) { voice_off(tr, ps.arp_last[tr]); ps.arp_last[tr] = -1; }
            if (in->role == ROLE_HIT && in->rate && ps.nheld && track_plays_keys(tr) && (int32_t)(ps.tick - ps.hit_next[tr]) >= 0) {
                ps.hit_next[tr] = ps.tick + rate_ticks(in->rate);
                voice_on(tr, ps.held[ps_rand(&ps.rnd) % ps.nheld], ps.held_vel, ps_rand(&ps.rnd) & 7u);
            }
        }
        if (sc.mode == MODE_DIALOG && (int32_t)(ps.tick - ps.dlg_next) >= 0) { ps.dlg_next = ps.tick + TPB / 2u; dialog_tick(); }
        if (ps.playing) {                            /* the loops */
            uint32_t lt = ps.tick % loop_ticks();
            for (tr = 0; tr < PS_TRACKS; tr++) {
                if (!track_live(tr)) continue;
                for (k = 0; k < ps.loop_n[tr]; k++) {
                    lev_t *e = &ps.loop[tr][k];
                    if (e->len == 0xFFFFu) continue;
                    if (e->tick == lt) {
                        ps.loop_on[tr][e->note & 127u] = 1;
                        if (sc.t[tr].role != ROLE_ARP) role_on(tr, e->note, e->vel);
                    }
                    if ((e->tick + e->len) % loop_ticks() == lt) {
                        ps.loop_on[tr][e->note & 127u] = 0;
                        if (sc.t[tr].role == ROLE_PAD) chord_off(tr, e->note);
                        else if (sc.t[tr].role == ROLE_LEAD) voice_off(tr, e->note);
                    }
                }
            }
        }
    }
}

/* ---------------------------------------------------------------- LFOs --- */
static void lfo_block(uint32_t n)
{
    uint32_t k;
    for (k = 0; k < PS_LFOS; k++) {
        const lfo_t *l = &sc.lfo[k];
        uint32_t inc, ph0 = ps.lfo_ph[k];
        int32_t v;
        if (l->sync) {                                /* synced: 1/16 .. 8 bars by the rate's top bits */
            static const uint16_t BEATS_X4[8] = {1, 2, 4, 8, 16, 32, 64, 128};   /* quarter beats */
            uint32_t q = BEATS_X4[(l->rate >> 4) & 7u];
            inc = (uint32_t)(((uint64_t)sc.bpm * 4u * 0x100000000ull) / (60u * AB_FS * q)) * n;
        } else
            inc = AB_LFO_INC[l->rate & 127u] * n;
        ps.lfo_ph[k] = ph0 + inc;
        switch (l->shape) {
        case LW_TRI: v = ph0 < 0x80000000u ? (int32_t)(ph0 >> 15) - 32768 : 32767 - (int32_t)((ph0 - 0x80000000u) >> 15); break;
        case LW_SAW: v = (int32_t)(ph0 >> 16) - 32768; break;
        case LW_SQR: v = ph0 < 0x80000000u ? 32767 : -32767; break;
        case LW_SH: if (ps.lfo_ph[k] < ph0) ps.lfo_sh[k] = (int32_t)(ps_rand(&ps.rnd) & 0xFFFFu) - 32768; v = ps.lfo_sh[k]; break;
        case LW_DRIFT:
            if (ps.lfo_ph[k] < ph0) ps.lfo_sh[k] = (int32_t)(ps_rand(&ps.rnd) & 0xFFFFu) - 32768;
            ps.lfo_dr[k] += (ps.lfo_sh[k] - ps.lfo_dr[k]) >> 6;
            v = ps.lfo_dr[k];
            break;
        default: v = ps_sin(ph0); break;
        }
        ps.lfo_v[k] = v;
    }
}

/* the keys from the main loop come through a queue: the audio interrupt plays them (no voice changed under it) */
static uint32_t kq[32];
static volatile uint8_t kq_w, kq_r, kq_reset;
static void ps_key_q(int32_t note, uint32_t vel, uint32_t down)
{
    uint8_t w = kq_w;
    if ((uint8_t)(w - kq_r) >= 32u) return;
    kq[w & 31u] = (uint32_t)(note & 127) | (vel & 127u) << 8 | (down ? 1u << 16 : 0u);
    kq_w = (uint8_t)(w + 1u);
}
static void ps_reset_voices(void);

/* ---------------------------------------------------------------- render --- */
static void dsp_render(int32_t *out, uint32_t n)      /* n == AB_BLOCK; out: L, R interleaved, Q15 */
{
    int32_t L[AB_BLOCK], R[AB_BLOCK];
    uint32_t i, k, nact = 0;
    int32_t g_to = ps.quiet ? 0 : 32768, master = ps.master;
    uint32_t pk = 0;
    for (i = 0; i < n; i++) L[i] = R[i] = 0;
    if (kq_reset) { kq_reset = 0; ps_reset_voices(); }
    while (kq_r != kq_w) { uint32_t e = kq[kq_r & 31u]; kq_r = (uint8_t)(kq_r + 1u); ps_key((int32_t)(e & 127u), (e >> 8) & 127u, (e >> 16) & 1u); }
    morph_block();
    lfo_block(n);
    mod_block();
    clock_block(n);
    /* the governor: the audio interrupt's share of the CPU (abyss.c measures it) sets how many voices may sound;
     * too many: the oldest let go quickly. On an FM-1 at 240 MHz it rarely acts; in a slower emulator it keeps the sound whole */
    if (++ps.gov_n >= 64u) {
        uint32_t load = audio_cpu_q8 >> 8, act = 0;
        ps.gov_n = 0;
        if (load > 80u && ps.vmax > 3u) ps.vmax--;
        else if (load < 58u && ps.vmax < PS_VOICES) ps.vmax++;
        ps.unimax = load > 88u ? 1u : load > 72u ? 2u : 3u;
        for (k = 0; k < PS_VOICES; k++) act += ps.v[k].on && !ps.v[k].fast;
        while (act > ps.vmax) {
            uint32_t best = 0xFFFFFFFFu, at = PS_VOICES;
            for (k = 0; k < PS_VOICES; k++) if (ps.v[k].on && !ps.v[k].fast) {
                uint32_t a = ps.v[k].age + (ps.v[k].rel ? 0u : 0x80000000u);
                if (a < best) { best = a; at = k; }
            }
            if (at == PS_VOICES) break;
            ps.v[at].fast = 1; ps.v[at].rel = 1; act--;
        }
    }
    for (k = 0; k < PS_VOICES; k++) if (ps.v[k].on) { voice_render(&ps.v[k], L, R, n); nact++; }
    fx_render(L, R, n);
    room_render(L, R, n);
    {
        int32_t tr = sc.fx[FX_LEVEL] ? sc.fx[FX_LEVEL] : 64;
        if (tr != 64) for (i = 0; i < n; i++) { L[i] = (int32_t)(((int64_t)L[i] * tr) >> 6); R[i] = (int32_t)(((int64_t)R[i] * tr) >> 6); }
    }
    for (i = 0; i < n; i++) {
        int32_t l = L[i], r = R[i];
        ps.outg += (g_to - ps.outg) >> 7;
        l = (int32_t)(((int64_t)l * ps.outg >> 15) * master >> 15);
        r = (int32_t)(((int64_t)r * ps.outg >> 15) * master >> 15);
        /* a soft ceiling */
        if (l > 24000) l = 24000 + ((l - 24000) >> 2); else if (l < -24000) l = -24000 + ((l + 24000) >> 2);
        if (r > 24000) r = 24000 + ((r - 24000) >> 2); else if (r < -24000) r = -24000 + ((r + 24000) >> 2);
        l = ps_clamp(l, -32767, 32767); r = ps_clamp(r, -32767, 32767);
        out[2u * i] = l; out[2u * i + 1u] = r;
        if ((uint32_t)(l < 0 ? -l : l) > pk) pk = (uint32_t)(l < 0 ? -l : l);
    }
    if (pk > ps.peak) ps.peak = pk;
    ps.drone = (uint8_t)nact;
    if (!nact) ps.gate = 0;
}

static void ps_reset_voices(void)
{
    uint32_t i;
    for (i = 0; i < PS_VOICES; i++) ps.v[i].on = 0;
    for (i = 0; i < PS_TRACKS; i++) { ps.arp_last[i] = -1; ps.arp_vn[i] = 0; }
    ps.nheld = 0;
}
static void dsp_init(void)
{
    ps.vmax = PS_VOICES; ps.unimax = 3;
    ps.rnd = 0xC0FFEEu;
    ps.outg = 32768;
    ps.master = 26000;
    ps.bars = 2;
    wt_make();
    ps_reset_voices();
}

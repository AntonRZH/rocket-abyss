/* ROCKET PADS: the FM-1's face. The 16 white keys are the pads of the bank shown, the first four black keys the
 * banks A..D; buttons and knobs:
 *   OCT- / OCT+  the bank (KEYS: the octave)          SCALE  KEYS mode: the pad chosen, on every key, in a scale
 *   FX           the effects page; held: a key turns that effect on or off
 *   ENV          TRIM page (start, end, attack, release)   EDIT  PAD page; held: a key chooses that pad silently
 *   GLO          SONG page (tempo, swing, quantise, bars)  HOME  the next page
 *   LFO          resample: the output into the pad chosen (again: stop)
 *   SAVE         keep everything (pads, patterns, a resampled sound) in the flash - stopped
 *   ARP          the metronome    SEQ  the chain (patterns one after another)
 *   PLAY         play / stop      REC  record (held: a key erases that pad from the pattern)
 *   SELECT       the pages        ALGORITHM  the DJ filter        PRESETS  the pattern (playing: next at its end)
 * MIDI: channel 1 notes 36..99 the 64 pads, channel 2 the pad chosen in KEYS; START, STOP, the clock's tempo. */

#include "gfx.c"

#define C_BG RGB(0x08, 0x10, 0x26)        /* ROCKET: night blue, yellow, white; red for recording */
#define C_INK RGB(0xF2, 0xF0, 0xE8)
#define C_DIM RGB(0x86, 0x92, 0xB4)
#define C_RULE RGB(0x22, 0x30, 0x58)
#define C_ACC RGB(0xFF, 0xD0, 0x00)       /* yellow: the accent */
#define C_CYN RGB(0x2E, 0x8B, 0xFF)       /* blue */
#define C_RED RGB(0xE8, 0x20, 0x2A)
#define C_CELL RGB(0x1A, 0x3C, 0x8A)
#define C_EMPTY RGB(0x10, 0x1A, 0x38)
#define C_FXON RGB(0xFF, 0xD0, 0x00)
#define MX 14

enum { BT_OCTDN = 0, BT_OCTUP = 1, BT_FX = 2, BT_SCL = 3, BT_ENV = 4, BT_LFO = 5, BT_EDIT = 6, BT_GLO = 7,
       BT_HOME = 8, BT_SAVE = 9, BT_ARP = 10, BT_SEQ = 11, BT_PLAY = 12, BT_REC = 13 };
enum { EN_SELECT = 0, EN_ALGO = 1, EN_K1 = 2, EN_PRESETS = 6 };
static const uint8_t WK[16] = {0, 2, 4, 5, 7, 9, 11, 12, 14, 16, 17, 19, 21, 23, 24, 26};   /* white keys */
static const uint8_t BK[11] = {1, 3, 6, 8, 10, 13, 15, 18, 20, 22, 25};                    /* black keys */

enum { PG_PAD, PG_TRIM, PG_PLAY, PG_FX, PG_SONG, PG_KEYS, PG_LEAD, PG_LEAD2, PG_COUNT };
static const char *const PG_NAME[PG_COUNT] = {"PAD", "TRIM", "PLAY", "FX", "SONG", "KEYS", "LEAD", "LEAD 2"};

static const char *const SCALE_NAME[9] = {"CHROM", "MAJOR", "MINOR", "DORIAN", "PHRYG", "MIXO",
                                          "HARM", "PENT+", "PENT-"};
static const char *const MODE_NAME[M_COUNT] = {"ONE SHOT", "GATE", "LOOP"};
static const char *const QUANT_NAME[5] = {"OFF", "1/16", "1/8", "1/16T", "1/32"};
static const uint8_t QUANT_T[5] = {0, 24, 48, 16, 12};

static struct {
    uint8_t page, bank, sel, fxsel;
    int8_t oct;
    uint32_t keys;                        /* the note keys as last seen */
    uint8_t full, live;
    uint32_t frames;
    uint32_t enc_ms[FM1_NENC];
    uint8_t rec_down, rec_used, fx_down, fx_used, edit_down;
    int16_t rec_ev[27];                   /* the event a held key is recording (its length when let go), -1 none */
    uint32_t rec_t0[27];
    uint32_t key_age[27];                 /* KEYS: the voice each key started */
    uint32_t hit_ms[PD_N];
    char msg[24];
    uint32_t msg_ms;
    int16_t ram_pad;                      /* the pad playing the resampled sound from RAM (-1 none) */
    const uint8_t *ram_old_src;           /* what that pad had before */
    uint32_t ram_old_len;
    uint16_t ram_old_rate;
    uint32_t ck_ms[32], ck_n, ck_last;
    uint32_t band[15];
    uint32_t remote_ms;
    uint32_t free_kb;
} ui;

static void say(const char *s) { uint32_t i; for (i = 0; s[i] && i < sizeof ui.msg - 1u; i++) ui.msg[i] = s[i]; ui.msg[i] = 0; ui.msg_ms = fm1_ms + 1400u; }

/* ------------------------------------------------------------- values --- */
static char *put_u(char *b, uint32_t v)
{
    char t[10];
    uint32_t n = 0;
    do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n) *b++ = t[--n];
    *b = 0;
    return b;
}
static char *put_i(char *b, int32_t v) { if (v < 0) { *b++ = '-'; v = -v; } else if (v > 0) *b++ = '+'; return put_u(b, (uint32_t)v); }
static char *put_s(char *b, const char *s) { while (*s) *b++ = *s++; *b = 0; return b; }

/* the pages' four values: get, set (clamped), and how they read */
static int32_t pv_get(uint32_t pg, uint32_t k)
{
    pad_t *p = &pd[ui.sel];
    switch (pg * 4u + k) {
    case 0: return p->vol; case 1: return p->pitch; case 2: return p->pan; case 3: return p->cut;
    case 4: return p->start; case 5: return p->end; case 6: return p->atk; case 7: return p->rel;
    case 8: return p->mode; case 9: return p->rev; case 10: return p->choke; case 11: return p->fine;
    case 12: return ui.fxsel; case 13: return sg.fxa[ui.fxsel]; case 14: return sg.fxb[ui.fxsel]; case 15: return (sg.fxon >> ui.fxsel) & 1u;
    case 16: return sg.bpm; case 17: return sg.swing; case 18: return sg.quant; case 19: return pt[pd_st.pat].bars ? pt[pd_st.pat].bars : 1;
    case 20: return sg.keys; case 21: return sg.scale; case 22: return (int32_t)sg.root - 12; case 23: return sg.metro;
    case 24: return sg.lmode; case 25: return sg.lrate; case 26: return sg.lring; case 27: return sg.lmix;
    case 28: return sg.lchord; case 29: return (int32_t)sg.loct - 2; case 30: return sg.ltone; default: return sg.lgate;
    }
}
static const int16_t PV_MIN[32] = {0, -24, 0, 0, 0, 0, 0, 0, 0, 0, 0, -50, 0, 0, 0, 0, 60, 0, 0, 1, 0, 0, -12, 0,
                                   0, 0, 0, 0, 0, -2, 0, 5};
static const int16_t PV_MAX[32] = {100, 24, 100, 100, 1000, 1000, 100, 100, 2, 1, 4, 50, 15, 100, 100, 1, 220, 75, 4, 4, 1, 8, 12, 1,
                                   L_COUNT - 1, 4, 100, 100, 4, 2, 100, 100};
static void pv_set(uint32_t pg, uint32_t k, int32_t v)
{
    pad_t *p = &pd[ui.sel];
    uint32_t id = pg * 4u + k;
    v = pd_clamp(v, PV_MIN[id], PV_MAX[id]);
    switch (id) {
    case 0: p->vol = (uint8_t)v; break; case 1: p->pitch = (int8_t)v; break; case 2: p->pan = (uint8_t)v; break; case 3: p->cut = (uint8_t)v; break;
    case 4: p->start = (uint16_t)(v < p->end - 10 ? v : p->end - 10); break;
    case 5: p->end = (uint16_t)(v > p->start + 10 ? v : p->start + 10); break;
    case 6: p->atk = (uint8_t)v; break; case 7: p->rel = (uint8_t)v; break;
    case 8: p->mode = (uint8_t)v; break; case 9: p->rev = (uint8_t)v; break; case 10: p->choke = (uint8_t)v; break; case 11: p->fine = (int8_t)v; break;
    case 12: ui.fxsel = (uint8_t)v; break; case 13: sg.fxa[ui.fxsel] = (uint8_t)v; break; case 14: sg.fxb[ui.fxsel] = (uint8_t)v; break;
    case 15: sg.fxon = (uint16_t)(v ? sg.fxon | 1u << ui.fxsel : sg.fxon & ~(1u << ui.fxsel)); break;
    case 16: sg.bpm = (uint8_t)v; break; case 17: sg.swing = (uint8_t)v; break; case 18: sg.quant = (uint8_t)v; break;
    case 19: pt[pd_st.pat].bars = (uint8_t)(v == 3 ? (pt[pd_st.pat].bars == 4 ? 2 : 4) : v); break;
    case 20: sg.keys = (uint8_t)v; break; case 21: sg.scale = (uint8_t)v; break; case 22: sg.root = (uint8_t)(v + 12); break;
    case 23: sg.metro = (uint8_t)v; break;
    case 24: sg.lmode = (uint8_t)v; break; case 25: sg.lrate = (uint8_t)v; break; case 26: sg.lring = (uint8_t)v; break;
    case 27: sg.lmix = (uint8_t)v; break; case 28: sg.lchord = (uint8_t)v; break; case 29: sg.loct = (uint8_t)(v + 2); break;
    case 30: sg.ltone = (uint8_t)v; break; default: sg.lgate = (uint8_t)v; break;
    }
}
static const char *pv_label(uint32_t pg, uint32_t k)
{
    static const char *const L[32] = {"VOLUME", "PITCH", "PAN", "FILTER", "START", "END", "ATTACK", "RELEASE",
                                      "MODE", "REVERSE", "CHOKE", "FINE", "EFFECT", "", "", "ON", "TEMPO", "SWING",
                                      "QUANT", "BARS", "KEYS", "SCALE", "TRANSP", "METRO",
                                      "MODE", "RATE", "RING", "MIX", "CHORD", "OCTAVE", "TONE", "GATE"};
    if (pg == PG_FX && k == 1u) return FX_A[ui.fxsel];
    if (pg == PG_FX && k == 2u) return FX_B[ui.fxsel];
    return L[pg * 4u + k];
}
static void pv_text(uint32_t pg, uint32_t k, char *b)
{
    int32_t v = pv_get(pg, k);
    uint32_t id = pg * 4u + k;
    switch (id) {
    case 1: case 22: put_i(b, v); break;
    case 2: if (v == 50) put_s(b, "C"); else { b = put_s(b, v < 50 ? "L" : "R"); put_u(b, (uint32_t)(v < 50 ? 50 - v : v - 50) * 2u); } break;
    case 3: if (v >= 100) put_s(b, "OPEN"); else put_u(b, (uint32_t)v); break;
    case 4: case 5: { char *q = put_u(b, (uint32_t)v / 10u); *q++ = '.'; q = put_u(q, (uint32_t)v % 10u); put_s(q, "%"); break; }
    case 8: put_s(b, MODE_NAME[v]); break;
    case 9: case 15: case 20: case 23: put_s(b, v ? "ON" : "OFF"); break;
    case 10: if (!v) put_s(b, "OFF"); else put_u(b, (uint32_t)v); break;
    case 11: put_i(b, v); break;
    case 12: put_s(b, FX_NAME[v]); break;
    case 17: { char *q = put_u(b, (uint32_t)v); put_s(q, "%"); break; }
    case 18: put_s(b, QUANT_NAME[v]); break;
    case 21: put_s(b, SCALE_NAME[v]); break;
    case 24: put_s(b, L_NAME[v]); break;
    case 25: { static const char *const R[5] = {"1/8", "1/8T", "1/16", "1/16T", "1/32"}; put_s(b, R[v]); break; }
    case 28: put_s(b, LCH_NAME[v]); break;
    case 29: put_i(b, v); break;
    case 31: { char *q = put_u(b, (uint32_t)v); put_s(q, "%"); break; }
    default: put_u(b, (uint32_t)v); break;
    }
}

/* ------------------------------------------------------------- recording --- */
static uint32_t now_tick(void) { return pd_st.tick; }
static int32_t rec_add(uint32_t pad, int32_t semi, uint32_t vel)
{
    pat_t *p = &pt[pd_st.pat];
    uint32_t t = now_tick(), q = QUANT_T[sg.quant], len = pat_ticks(pd_st.pat), i;
    int32_t skip = 0;
    (void)semi;
    if (p->n >= PT_EV) { say("PATTERN FULL"); return -1; }
    if (q) {
        uint32_t qt = (t + q / 2u) / q * q;
        skip = qt > t;                                 /* (rounded forward: this pass has already played it) */
        t = qt % len;
    }
    for (i = 0; i < p->n; i++)
        if (p->e[i].tick == t && p->e[i].pad == pad) return (int32_t)i;   /* (there already) */
    p->e[p->n].tick = (uint16_t)t;
    p->e[p->n].len = TP16;
    p->e[p->n].pad = (uint8_t)pad;
    p->e[p->n].vel = (uint8_t)(skip ? vel | 0x80u : vel);   /* (bit 7: skip it once) */
    p->n++;
    return (int32_t)(p->n - 1u);
}
static void rec_erase(uint32_t pad)
{
    pat_t *p = &pt[pd_st.pat];
    uint32_t i, j = 0, f = irq_save();
    for (i = 0; i < p->n; i++)
        if (p->e[i].pad != pad) p->e[j++] = p->e[i];
    p->n = (uint8_t)j;
    irq_restore(f);
}

/* ------------------------------------------------------------- transport --- */
static void play(int on)
{
    if (on && !pd_st.playing) {
        pd_st.tick = 0; pd_st.tacc = 0; pd_st.ticks_all = 0;
        pd_st.pat = pd_st.pat_next;
        pd_st.playing = 1;
        PD_OUT(0x0Fu | 0xFAu << 8);
    } else if (!on && pd_st.playing) {
        uint32_t k;
        pd_st.playing = 0;
        PD_OUT(0x0Fu | 0xFCu << 8);
        pd_st.rec = 0;
        for (k = 0; k < PD_VOICES; k++)
            if (vc[k].on && vc[k].mode != M_ONESHOT && !vc[k].held) vc[k].rel = 1;
    }
}

/* store (pads_store.c) */
static int pads_save(void);
static void rs_finish(void);

/* ------------------------------------------------------------- keys and buttons --- */
static int32_t key_semis(uint32_t i)               /* KEYS: key i -> semitones from the pad's own pitch (or 99: none) */
{
    int32_t s;
    if (sg.scale == 0u) s = (int32_t)i - 7;        /* key 7 (C) the pad as it is */
    else {
        int32_t j = -1, d, len = SCALE_LEN[sg.scale], k;
        for (k = 0; k < 16; k++) if (WK[k] == i) j = k;
        if (j < 0) return 99;                      /* (in a scale only the white keys play) */
        d = j - 4;                                 /* the fifth white key (C) the root */
        s = SCALE[sg.scale][((d % len) + len) % len] + 12 * (d >= 0 ? d / len : -((-d + len - 1) / len));
    }
    return s + (int32_t)sg.root - 12 + ui.oct * 12;
}
static void key_down(uint32_t i, uint32_t vel)
{
    int32_t j = -1, k;
    for (k = 0; k < 16; k++) if (WK[k] == i) j = k;
    if (sg.keys) {                                     /* KEYS: the chosen pad, chromatic or in the scale */
        int32_t s = key_semis(i);
        if (s == 99) return;
        if (sg.lmode == L_KEYS) { lead_key(s, 1); return; }   /* (LEAD on KEYS: the keys play the lead) */
        pad_on(ui.sel, s, vel);
        ui.key_age[i] = vc_age;
        ui.hit_ms[ui.sel] = fm1_ms;
        return;
    }
    if (j < 0) {                                       /* black keys: the banks */
        for (k = 0; k < 4; k++) if (BK[k] == i) { ui.bank = (uint8_t)k; ui.sel = (uint8_t)(ui.bank * 16u + ui.sel % 16u); }
        return;
    }
    {
        uint32_t p = ui.bank * 16u + (uint32_t)j;
        if (ui.fx_down) {                              /* FX held: that effect on / off */
            sg.fxon ^= (uint16_t)(1u << j);
            ui.fxsel = (uint8_t)j;
            ui.fx_used = 1;
            return;
        }
        if (ui.rec_down) {                             /* REC held: the pad out of the pattern */
            rec_erase(p);
            ui.rec_used = 1;
            say("ERASED");
            return;
        }
        ui.sel = (uint8_t)p;
        if (ui.edit_down) return;                      /* EDIT held: chosen, not played */
        pad_on(p, 0, vel);
        ui.hit_ms[p] = fm1_ms;
        ui.rec_ev[i] = -1;
        if (pd_st.rec && pd_st.playing) {
            ui.rec_ev[i] = (int16_t)rec_add(p, 0, vel);
            ui.rec_t0[i] = pd_st.ticks_all;
        }
    }
}
static void key_up(uint32_t i)
{
    int32_t j = -1, k;
    for (k = 0; k < 16; k++) if (WK[k] == i) j = k;
    if (sg.keys && sg.lmode == L_KEYS) { int32_t s = key_semis(i); if (s != 99) lead_key(s, 0); return; }
    if (sg.keys) {
        for (k = 0; k < (int32_t)PD_VOICES; k++)
            if (vc[k].on && vc[k].age == ui.key_age[i] && vc[k].held) { vc[k].held = 0; if (vc[k].mode != M_ONESHOT) vc[k].rel = 1; }
        return;
    }
    if (j < 0) return;
    pad_off(ui.bank * 16u + (uint32_t)j);
    if (ui.rec_ev[i] >= 0 && pd_st.rec) {
        uint32_t d = pd_st.ticks_all - ui.rec_t0[i];
        pt[pd_st.pat].e[ui.rec_ev[i]].len = (uint16_t)(d < 1u ? 1u : d > 4u * 4u * TPB ? 4u * 4u * TPB : d);
    }
    ui.rec_ev[i] = -1;
}
static void page_go(uint32_t pg) { ui.page = (uint8_t)(pg % PG_COUNT); }
static void button(uint32_t b)
{
    switch (b) {
    case BT_OCTDN: if (sg.keys) { if (ui.oct > -3) ui.oct--; } else { ui.bank = (uint8_t)((ui.bank + 3u) & 3u); ui.sel = (uint8_t)(ui.bank * 16u + ui.sel % 16u); } break;
    case BT_OCTUP: if (sg.keys) { if (ui.oct < 3) ui.oct++; } else { ui.bank = (uint8_t)((ui.bank + 1u) & 3u); ui.sel = (uint8_t)(ui.bank * 16u + ui.sel % 16u); } break;
    case BT_FX: ui.fx_down = 1; ui.fx_used = 0; page_go(PG_FX); break;
    case BT_SCL: sg.keys = (uint8_t)!sg.keys; say(sg.keys ? "KEYS ON" : "KEYS OFF"); if (sg.keys) page_go(PG_KEYS); break;
    case BT_ENV: page_go(PG_TRIM); break;
    case BT_LFO:
        if (!rsm.on) { rs_start(); say("RESAMPLING"); }
        else rs_finish();
        break;
    case BT_EDIT: ui.edit_down = 1; page_go(PG_PAD); break;
    case BT_GLO: page_go(PG_SONG); break;
    case BT_HOME: page_go(ui.page + 1u); break;
    case BT_SAVE:
        if (pd_st.playing || rsm.on) say("STOP TO SAVE");
        else say(pads_save() ? "NOT SAVED" : "SAVED");
        break;
    case BT_ARP: page_go(ui.page == PG_LEAD ? PG_LEAD2 : PG_LEAD); break;   /* LEAD -> LEAD 2 */
    case BT_SEQ: sg.chain = (uint8_t)!sg.chain; say(sg.chain ? "CHAIN ON" : "CHAIN OFF"); break;
    case BT_PLAY: play(!pd_st.playing); break;
    case BT_REC: ui.rec_down = 1; ui.rec_used = 0; break;
    }
}
static void button_up(uint32_t b)
{
    if (b == BT_REC) {
        ui.rec_down = 0;
        if (!ui.rec_used) {                            /* a tap: record on / off (and play, if stopped) */
            pd_st.rec = (uint8_t)!pd_st.rec;
            if (pd_st.rec && !pd_st.playing) play(1);
        }
    } else if (b == BT_FX) ui.fx_down = 0;
    else if (b == BT_EDIT) ui.edit_down = 0;
}

/* FM1 Pocket's controller, CCs on MIDI channel 15: 1 PLAY (0 stop) 2 REC 3 the pattern 4 tempo-60 (5: tempo-120) 6 swing
 * 7 quantise 8 metronome 9 chain 10 the DJ filter 11 the bank 12 KEYS 13 scale 14 transpose+12; 16..31 the effects on
 * (64 and up), 32..47 their first value, 48..63 their second (0..127 -> 0..100); 64 the pad chosen, then on it 65 volume
 * 66 pitch+64 67 pan 68 filter 69 start 70 end 71 attack 72 release 73 mode 74 reverse 75 choke 76 fine+64; 80..87
 * LEAD (mode rate ring mix octave+2 tone gate chord); 90 the pattern's bars, 91 the pattern cleared (127), 93 a pad
 * erased from it. The FM-1 answers in kind: what changes here goes out on the same CCs (the phone follows), the pads
 * as notes on channel 1, START / STOP / the clock. */
static uint32_t pc(uint32_t v) { return v * 100u / 127u; }
static void remote_cc(uint32_t cc, uint32_t v)
{
    pad_t *p = &pd[ui.sel];
    if (cc >= 16u && cc < 32u) { sg.fxon = (uint16_t)(v >= 64u ? sg.fxon | 1u << (cc - 16u) : sg.fxon & ~(1u << (cc - 16u))); return; }
    if (cc >= 32u && cc < 48u) { sg.fxa[cc - 32u] = (uint8_t)pc(v); return; }
    if (cc >= 48u && cc < 64u) { sg.fxb[cc - 48u] = (uint8_t)pc(v); return; }
    switch (cc) {
    case 1: play(v >= 64u); break;
    case 2: pd_st.rec = v >= 64u; if (pd_st.rec && !pd_st.playing) play(1); break;
    case 3: pd_st.pat_next = (uint8_t)(v % PT_N); if (!pd_st.playing) pd_st.pat = pd_st.pat_next; break;
    case 4: sg.bpm = (uint8_t)pd_clamp((int32_t)v + 60, 60, 220); break;
    case 5: sg.bpm = (uint8_t)pd_clamp((int32_t)v + 120, 60, 220); break;
    case 6: sg.swing = (uint8_t)(v > 75u ? 75u : v); break;
    case 7: sg.quant = (uint8_t)(v % 5u); break;
    case 8: sg.metro = v >= 64u; break;
    case 9: sg.chain = v >= 64u; break;
    case 10: sg.master_cut = (uint8_t)(v >= 126u ? 128u : v); break;
    case 11: ui.bank = (uint8_t)(v & 3u); ui.sel = (uint8_t)(ui.bank * 16u + ui.sel % 16u); break;
    case 12: sg.keys = v >= 64u; break;
    case 13: sg.scale = (uint8_t)(v % 9u); break;
    case 14: sg.root = (uint8_t)pd_clamp((int32_t)v, 0, 24); break;
    case 64: ui.sel = (uint8_t)(v % PD_N); ui.bank = (uint8_t)(ui.sel / 16u); break;
    case 65: p->vol = (uint8_t)pc(v); break;
    case 66: p->pitch = (int8_t)pd_clamp((int32_t)v - 64, -24, 24); break;
    case 67: p->pan = (uint8_t)pc(v); break;
    case 68: p->cut = (uint8_t)pc(v); break;
    case 69: p->start = (uint16_t)pd_clamp((int32_t)(v * 1000u / 127u), 0, p->end - 10); break;
    case 70: p->end = (uint16_t)pd_clamp((int32_t)(v * 1000u / 127u), p->start + 10, 1000); break;
    case 71: p->atk = (uint8_t)pc(v); break;
    case 72: p->rel = (uint8_t)pc(v); break;
    case 73: p->mode = (uint8_t)(v % M_COUNT); break;
    case 74: p->rev = v >= 64u; break;
    case 75: p->choke = (uint8_t)(v % 5u); break;
    case 76: p->fine = (int8_t)pd_clamp((int32_t)v - 64, -50, 50); break;
    case 80: sg.lmode = (uint8_t)(v % L_COUNT); break;
    case 81: sg.lrate = (uint8_t)(v % 5u); break;
    case 82: sg.lring = (uint8_t)pc(v); break;
    case 83: sg.lmix = (uint8_t)pc(v); break;
    case 84: sg.loct = (uint8_t)(v % 5u); break;
    case 85: sg.ltone = (uint8_t)pc(v); break;
    case 86: sg.lgate = (uint8_t)pd_clamp((int32_t)pc(v), 5, 100); break;
    case 87: sg.lchord = (uint8_t)(v % 5u); break;
    case 90: pt[pd_st.pat].bars = (uint8_t)(v == 2u || v == 4u ? v : 1u); break;
    case 91: if (v >= 64u) { uint32_t f = irq_save(); pt[pd_st.pat].n = 0; irq_restore(f); } break;
    case 93: rec_erase(v % PD_N); break;
    }
    ui.remote_ms = fm1_ms;
}
/* what is here, as the CCs above: what changed since the last look goes out (a few each frame) */
static uint32_t remote_val(uint32_t cc)
{
    pad_t *p = &pd[ui.sel];
    if (cc >= 16u && cc < 32u) return (sg.fxon >> (cc - 16u)) & 1u ? 127u : 0u;
    if (cc >= 32u && cc < 48u) return sg.fxa[cc - 32u] * 127u / 100u;
    if (cc >= 48u && cc < 64u) return sg.fxb[cc - 48u] * 127u / 100u;
    switch (cc) {
    case 1: return pd_st.playing ? 127u : 0u; case 2: return pd_st.rec ? 127u : 0u; case 3: return pd_st.pat_next;
    case 4: return sg.bpm <= 187u ? sg.bpm - 60u : 255u; case 5: return sg.bpm > 187u ? sg.bpm - 120u : 255u;
    case 6: return sg.swing; case 7: return sg.quant; case 8: return sg.metro ? 127u : 0u; case 9: return sg.chain ? 127u : 0u;
    case 10: return sg.master_cut > 127u ? 127u : sg.master_cut; case 11: return ui.bank; case 12: return sg.keys ? 127u : 0u;
    case 13: return sg.scale; case 14: return sg.root;
    case 64: return ui.sel; case 65: return p->vol * 127u / 100u; case 66: return (uint32_t)(p->pitch + 64);
    case 67: return p->pan * 127u / 100u; case 68: return p->cut * 127u / 100u; case 69: return p->start * 127u / 1000u;
    case 70: return p->end * 127u / 1000u; case 71: return p->atk * 127u / 100u; case 72: return p->rel * 127u / 100u;
    case 73: return p->mode; case 74: return p->rev ? 127u : 0u; case 75: return p->choke; case 76: return (uint32_t)(p->fine + 64);
    case 80: return sg.lmode; case 81: return sg.lrate; case 82: return sg.lring * 127u / 100u; case 83: return sg.lmix * 127u / 100u;
    case 84: return sg.loct; case 85: return sg.ltone * 127u / 100u; case 86: return sg.lgate * 127u / 100u; case 87: return sg.lchord;
    case 90: return pt[pd_st.pat].bars ? pt[pd_st.pat].bars : 1u;
    default: return 255u;
    }
}
static void remote_echo(void)                     /* (ui_frame) */
{
    static uint8_t last[96];
    static uint32_t at;
    uint32_t sent = 0, k;
    if (!midi_out_room()) return;
    for (k = 0; k < 96u && sent < 12u; k++, at = (at + 1u) % 96u) {
        uint32_t cc = at, v = remote_val(cc);
        if (v > 127u || last[cc] == (uint8_t)(v + 1u)) continue;
        last[cc] = (uint8_t)(v + 1u);
        midi_out_event(0x0Bu | 0xBEu << 8 | cc << 16 | v << 24);
        sent++;
    }
}
static void midi_poll(void)
{
    if (midi_in_overflow) { mi_r = mi_w; midi_in_overflow = 0; voices_all_off(); return; }
    while (mi_r != mi_w) {
        uint32_t pkt = midi_in_q[mi_r % MQ], s = (pkt >> 8) & 0xFFu, st = s & 0xF0u, ch = s & 0x0Fu;
        uint32_t d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24 & 0x7Fu, t = midi_in_ms[mi_r % MQ];
        mi_r++;
        if (s == 0xF8u) {                              /* the clock: the tempo over the last beat */
            ui.ck_ms[ui.ck_n++ & 31u] = t;
            ui.ck_last = t;
            if (ui.ck_n > 24u) {
                uint32_t dt = t - ui.ck_ms[(ui.ck_n - 25u) & 31u];
                if (dt >= 273u && dt <= 1000u) sg.bpm = (uint8_t)((60000u + dt / 2u) / dt);
            }
            continue;
        }
        if (s == 0xFAu) { play(0); play(1); continue; }
        if (s == 0xFCu) { play(0); continue; }
        if (st == 0xB0u && ch == 14u) { remote_cc(d1, d2); continue; }   /* FM1 Pocket: the phone as this firmware's controller */
        if (st == 0x90u && d2) {
            if (ch == 0u && d1 >= 36u && d1 < 36u + PD_N) {
                pad_on(d1 - 36u, 0, d2); ui.hit_ms[d1 - 36u] = fm1_ms;
                if (pd_st.rec && pd_st.playing) (void)rec_add(d1 - 36u, 0, d2);   /* (the phone's pads record too) */
            }
            else if (ch == 1u) { if (sg.lmode == L_KEYS) lead_key((int32_t)d1 - 60, 1); else pad_on(ui.sel, (int32_t)d1 - 60, d2); }
        } else if (st == 0x80u || st == 0x90u) {
            if (ch == 0u && d1 >= 36u && d1 < 36u + PD_N) pad_off(d1 - 36u);
            else if (ch == 1u) { if (sg.lmode == L_KEYS) lead_key((int32_t)d1 - 60, 0); else pad_off(ui.sel); }
        }
    }
}

static void ui_poll(void)                              /* keys, buttons, knobs, MIDI: often, also while the screen sends */
{
    uint32_t i, keys = fm1_in.notes, d = keys ^ ui.keys, rel = 0, pressed;
    for (i = 0; d && i < 27u; i++)
        if ((d >> i) & 1u) {
            if ((keys >> i) & 1u) key_down(i, 110u);
            else key_up(i);
        }
    ui.keys = keys;
    pressed = fm1_input_edges(&rel);
    for (i = 0; i < 14u; i++) {
        if ((pressed >> i) & 1u) button(i);
        if ((rel >> i) & 1u) button_up(i);
    }
    for (i = 0; i < FM1_NENC; i++) {
        int32_t s = fm1_enc_take(i);
        uint32_t now = fm1_ms, dt;
        if (!s) continue;
        if (i == EN_SELECT) { page_go(ui.page + (s > 0 ? 1u : PG_COUNT - 1u)); continue; }
        if (i == EN_ALGO) { sg.master_cut = (uint8_t)pd_clamp(sg.master_cut + s * 2, 0, 128); if (sg.master_cut > 62 && sg.master_cut < 66) sg.master_cut = 64; continue; }
        if (i == EN_PRESETS) {
            int32_t p = pd_clamp((int32_t)pd_st.pat_next + (s > 0 ? 1 : -1), 0, PT_N - 1);
            pd_st.pat_next = (uint8_t)p;
            if (!pd_st.playing) pd_st.pat = (uint8_t)p;
            continue;
        }
        dt = now - ui.enc_ms[i];
        ui.enc_ms[i] = now;
        {
            uint32_t k = i - EN_K1, id = ui.page * 4u + k;
            int32_t span = PV_MAX[id] - PV_MIN[id];
            if (span > 40) s *= dt < 30u ? (span > 200 ? 20 : 4) : dt < 70u ? (span > 200 ? 5 : 2) : 1;
            pv_set(ui.page, k, pv_get(ui.page, k) + s);
        }
    }
    if (ui.ck_n && fm1_ms - ui.ck_last > 600u) ui.ck_n = 0;
    midi_poll();
}
static void gfx_poll(void) { if (ui.live) ui_poll(); }

/* ------------------------------------------------------------- lights --- */
enum { LED_OFF, LED_DIM, LED_ON, LED_BREATH };
static void led_set(uint32_t id, uint32_t m)
{
    uint32_t p, r;
    for (p = 0; p < FM1_NCOL; p++)
        for (r = 1; r < 5u; r++)
            if (FM1_KEYMAP[r][p] == (int8_t)id) {
                uint8_t bit = (uint8_t)(1u << r);
                fm1_led[p] = m == LED_ON ? (uint8_t)(fm1_led[p] | bit) : (uint8_t)(fm1_led[p] & ~bit);
                fm1_led_dim[p] = m == LED_DIM ? (uint8_t)(fm1_led_dim[p] | bit) : (uint8_t)(fm1_led_dim[p] & ~bit);
                fm1_led_mid[p] = m == LED_DIM ? (uint8_t)(fm1_led_mid[p] | bit) : (uint8_t)(fm1_led_mid[p] & ~bit);
                fm1_led_breath[p] = m == LED_BREATH ? (uint8_t)(fm1_led_breath[p] | bit) : (uint8_t)(fm1_led_breath[p] & ~bit);
            }
}
static void ui_leds(void)
{
    uint32_t i;
    for (i = 0; i < 14u; i++) {
        uint32_t m = LED_DIM;
        if (i == BT_PLAY && pd_st.playing) m = LED_ON;
        else if (i == BT_REC) m = pd_st.rec ? LED_ON : LED_DIM;
        else if (i == BT_LFO && rsm.on) m = LED_BREATH;
        else if (i == BT_SCL && sg.keys) m = LED_ON;
        else if (i == BT_FX && sg.fxon) m = LED_ON;
        else if (i == BT_ARP && sg.lmode) m = ui.page == PG_LEAD || ui.page == PG_LEAD2 ? LED_ON : LED_BREATH;
        else if (i == BT_SEQ && sg.chain) m = LED_ON;
        else if (i == BT_SAVE && ui.ram_pad >= 0) m = LED_BREATH;
        else if ((i == BT_EDIT && ui.page == PG_PAD) || (i == BT_ENV && ui.page == PG_TRIM) || (i == BT_GLO && ui.page == PG_SONG))
            m = LED_ON;
        led_set(i, m);
    }
    for (i = 0; i < 27u; i++) {
        uint32_t m = LED_OFF, k;
        if ((ui.keys >> i) & 1u) m = LED_ON;
        else if (!sg.keys) {
            for (k = 0; k < 16u; k++)
                if (WK[k] == i) {
                    uint32_t p = ui.bank * 16u + k;
                    m = fm1_ms - ui.hit_ms[p] < 90u ? LED_ON : p == ui.sel ? LED_BREATH : sm_src[p] ? LED_DIM : LED_OFF;
                }
            for (k = 0; k < 4u; k++) if (BK[k] == i) m = k == ui.bank ? LED_ON : LED_DIM;
        } else if (key_semis(i) != 99) m = LED_DIM;
        led_set(14u + i, m);
    }
}

/* ------------------------------------------------------------- the screen --- */
static void cell(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t bg, uint16_t outline, const char *top, const char *name)
{
    char t[8];
    uint32_t i;
    gfx_fill(x, y, w, h, bg);
    if (outline != bg) {
        gfx_fill(x, y, w, 2, outline); gfx_fill(x, y + h - 2, w, 2, outline);
        gfx_fill(x, y, 2, h, outline); gfx_fill(x + w - 2, y, 2, h, outline);
    }
    if (top) gfx_text(x + 4, y + 2, &F_LABEL, top, C_DIM);
    for (i = 0; i < 6u && name[i]; i++) t[i] = name[i];
    t[i] = 0;
    gfx_text(x + 4, y + h - 17, &F_LABEL, t, bg == C_ACC || bg == C_FXON ? C_BG : C_INK);
}
static const char *pad_name(uint32_t p);           /* pads_store.c */
static void text_fit(int32_t x, int32_t y, const ab_font_t *f, const char *s, int32_t w, uint16_t c)   /* cut to w */
{
    char t[24];
    uint32_t n = 0;
    while (s[n] && n < sizeof t - 1u) { t[n] = s[n]; n++; }
    t[n] = 0;
    while (n && gfx_text_w(f, t) > w) t[--n] = 0;
    gfx_text(x, y, f, t, c);
}
static void draw(void)
{
    char b[32], *q;
    uint32_t k, now = fm1_ms;
    uint64_t hits = pd_st.hit64;
    pd_st.hit64 = 0;
    for (k = 0; k < PD_N; k++) if ((hits >> k) & 1u) ui.hit_ms[k] = now;
    gfx_fill(0, 0, W, H, C_BG);
    /* the header: bank, pattern, tempo, state */
    q = put_s(b, sg.keys ? "KEYS " : "BANK ");
    if (sg.keys) put_i(q, ui.oct); else { *q++ = (char)('A' + ui.bank); *q = 0; }
    gfx_text(8, 4, &F_LABEL, b, C_INK);
    q = put_s(b, "PAT "); q = put_u(q, pd_st.pat + 1u);
    if (pd_st.pat_next != pd_st.pat) { q = put_s(q, ">"); put_u(q, pd_st.pat_next + 1u); }
    gfx_text(78, 4, &F_LABEL, b, C_DIM);
    q = put_u(b, sg.bpm); put_s(q, " BPM");
    gfx_text(146, 4, &F_LABEL, b, C_DIM);
    if (rsm.on) {
        q = put_s(b, "OUT "); q = put_u(q, rsm.nblk * 16u / 1000u); *q++ = '.'; put_u(q, (rsm.nblk * 16u / 100u) % 10u);
        gfx_text(196, 4, &F_LABEL, b, C_RED);
    } else
        gfx_text(212, 4, &F_LABEL, pd_st.rec ? "REC" : pd_st.playing ? "PLY" : "", pd_st.rec ? C_RED : C_CYN);
    gfx_fill(6, 22, 228, 2, C_RULE);
    if (pd_st.playing) gfx_fill(6, 22, (int32_t)(228u * pd_st.tick / pat_ticks(pd_st.pat)), 2, pd_st.rec ? C_RED : C_ACC);
    /* the grid: the bank's pads, or the effects */
    for (k = 0; k < 16u; k++) {
        int32_t x = 6 + (int32_t)(k % 4u) * 58, y = 28 + (int32_t)(k / 4u) * 37;
        if (ui.page == PG_FX) {
            uint32_t onf = (sg.fxon >> k) & 1u;
            cell(x, y, 56, 35, onf ? C_FXON : C_EMPTY, k == ui.fxsel ? C_CYN : (onf ? C_FXON : C_EMPTY), 0, FX_NAME[k]);
        } else {
            uint32_t p = ui.bank * 16u + k, hit = now - ui.hit_ms[p] < 120u;
            char n2[4];
            put_u(n2, (uint32_t)(k + 1u));
            cell(x, y, 56, 35, hit ? C_ACC : sm_src[p] ? C_CELL : C_EMPTY, p == ui.sel ? C_CYN : (hit ? C_ACC : sm_src[p] ? C_CELL : C_EMPTY),
                 n2, sm_src[p] ? pad_name(p) : "");
        }
    }
    /* the page: its four values */
    gfx_fill(6, 178, 228, 1, C_RULE);
    q = put_s(b, PG_NAME[ui.page]);
    if (ui.page < PG_FX) { q = put_s(q, "  "); *q++ = (char)('A' + ui.sel / 16u); put_u(q, ui.sel % 16u + 1u); }
    gfx_text(8, 181, &F_LABEL, b, C_CYN);
    for (k = 0; k < 4u; k++) {
        char v[16];
        int32_t x = 6 + (int32_t)k * 58;
        text_fit(x + 2, 199, &F_LABEL, pv_label(ui.page, k), 54, C_DIM);
        pv_text(ui.page, k, v);
        text_fit(x + 2, 215, gfx_text_w(&F_VAL, v) <= 54 ? &F_VAL : &F_LABEL, v, 54, C_INK);
    }
    if (ui.msg_ms && (int32_t)(ui.msg_ms - now) > 0) {
        int32_t w = gfx_text_w(&F_MID, ui.msg);
        gfx_fill(20, 90, 200, 44, C_RULE);
        gfx_fill(20, 90, 200, 2, C_ACC);
        gfx_text((240 - w) / 2, 98, &F_MID, ui.msg, C_INK);
    }
}
static void ui_frame(void)
{
    uint32_t bnd, y0 = 0, run = 0;
    ui_leds();
    remote_echo();
    draw();
    ui.frames++;
    for (bnd = 0; bnd < 15u; bnd++) {                  /* only the bands that changed go out */
        uint32_t h = 2166136261u, i;
        const uint32_t *p = (const uint32_t *)&fb[bnd * 16u * W];
        for (i = 0; i < 16u * W / 2u; i += 3u) h = (h ^ p[i]) * 16777619u;
        if (h != ui.band[bnd] || ui.full) {
            ui.band[bnd] = h;
            if (!run) { y0 = bnd * 16u; run = 1; }
        } else if (run) { gfx_flush_rows(y0, bnd * 16u); run = 0; }
    }
    if (run) gfx_flush_rows(y0, 240u);
    ui.full = 0;
}
static void ui_init(void)
{
    uint32_t i;
    for (i = 0; i < 27u; i++) ui.rec_ev[i] = -1;
    ui.ram_pad = -1;
    ui.full = 1;
}

/* the intro: the name, sixteen pads lighting one after another */
static void vis_intro(uint32_t t, const char *build)
{
    uint32_t k;
    gfx_fill(0, 0, W, H, C_BG);
    gfx_text(MX, 20, &F_LABEL, "ROCKET", C_DIM);
    gfx_text(MX, 36, &F_BIG, "PADS", C_INK);
    for (k = 0; k < 16u; k++) {
        int32_t x = 40 + (int32_t)(k % 4u) * 42, y = 104 + (int32_t)(k / 4u) * 26;
        uint32_t lit = t / 70u % 20u == k;
        gfx_fill(x, y, 36, 20, lit ? C_ACC : t / 70u > k ? C_CELL : C_EMPTY);
    }
    gfx_text((240 - gfx_text_w(&F_LABEL, build)) / 2, 214, &F_LABEL, build, C_RULE);
}

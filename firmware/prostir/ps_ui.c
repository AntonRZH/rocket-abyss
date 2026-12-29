/* ROCKET PROSTIR: the FM-1's face.
 *   keys         play in the scene's scale and key (white keys: the scale's steps; a black key: the step to its left
 *                an octave up); OCT- / OCT+ the octave
 *   FX SCL ENV   the three tracks: press one to choose it (its pages, REC records it); press the chosen one again
 *                to mute it / let it sound
 *   HOME         SCENE page (the four macro knobs)     EDIT  SOUND pages      GLO  SPACE page     LFO  the LFO pages
 *   ARP          the mode: PLAY (all tracks on one key) > REC (loops track by track) > DIALOG (two tracks talk)
 *   PLAY         the loops play / stop     REC  record the chosen track into its loop (REC mode)
 *   SEQ          the chosen track's loop cleared        SAVE  the scene into a USER slot
 *   SELECT       the pages         PRESETS  the scene         ALGORITHM  the track
 * The screen: the space seen from above, you in the middle; each sound a light of its track's colour, bigger as it
 * nears; the rings 2, 8 and 25 m. The LFOs as three coloured lights on the right; a value a LFO or a knob moves
 * shows a bar of that colour under it. MIDI: notes on any channel play as the keys. */

#include "gfx.c"
#include "ps_presets.h"

#define C_BG RGB(0x00, 0x00, 0x00)        /* the space: black (the night blue for the rules) */
#define C_INK RGB(0xF2, 0xF0, 0xE8)
#define C_DIM RGB(0x80, 0x8C, 0xAC)
#define C_RULE RGB(0x1C, 0x2A, 0x50)
#define C_ACC RGB(0xFF, 0xD0, 0x00)
#define C_RED RGB(0xE8, 0x20, 0x2A)
#define MX 14
static const uint16_t C_TRK[PS_TRACKS] = {RGB(0x2E, 0x8B, 0xFF), RGB(0xFF, 0xD0, 0x00), RGB(0xE8, 0x30, 0x3A)};
static const uint16_t C_LFO[PS_LFOS] = {RGB(0x30, 0xE0, 0xC0), RGB(0xE0, 0x50, 0xE0), RGB(0xFF, 0x8A, 0x20)};
#define C_KNOB RGB(0xF2, 0xF0, 0xE8)

enum { BT_OCTDN = 0, BT_OCTUP = 1, BT_FX = 2, BT_SCL = 3, BT_ENV = 4, BT_LFO = 5, BT_EDIT = 6, BT_GLO = 7,
       BT_HOME = 8, BT_SAVE = 9, BT_ARP = 10, BT_SEQ = 11, BT_PLAY = 12, BT_REC = 13 };
enum { EN_SELECT = 0, EN_ALGO = 1, EN_K1 = 2, EN_PRESETS = 6 };
static const uint8_t WK[16] = {0, 2, 4, 5, 7, 9, 11, 12, 14, 16, 17, 19, 21, 23, 24, 26};
static const uint8_t BK[11] = {1, 3, 6, 8, 10, 13, 15, 18, 20, 22, 25};

enum { PG_SCENE, PG_MUSIC, PG_SOUND, PG_FILTER, PG_SHAPE, PG_VOICE, PG_MOVE, PG_MOVE2, PG_ARP, PG_FX, PG_SPACE,
       PG_LFO1, PG_LFO2, PG_LFO3, PG_MATRIX, PG_MATRIX2, PG_PATTERN, PG_REC, PG_COUNT };
static const char *const PG_NAME[PG_COUNT] = {"SCENE", "MUSIC", "SOUND", "FILTER", "SHAPE", "VOICE", "MOVE", "MOVE 2", "ARP",
                                              "FX", "SPACE", "LFO 1", "LFO 2", "LFO 3", "MATRIX", "MATRIX 2", "PATTERN", "REC"};
/* the menus, each with its own picture: the pages grouped by the button that opens them */
enum { G_HOME, G_SOUND, G_ARP, G_FX, G_LFO, G_SEQ, G_REC };
static uint32_t page_group(uint32_t pg)
{
    return pg <= PG_MUSIC ? G_HOME : pg <= PG_MOVE2 ? G_SOUND : pg == PG_ARP ? G_ARP : pg <= PG_SPACE ? G_FX
         : pg <= PG_MATRIX2 ? G_LFO : pg == PG_PATTERN ? G_SEQ : G_REC;
}
#define PS_NPAT (PS_NFACTORY * PS_TRACKS)      /* the patterns: every factory scene's three tracks */

#define PS_USER 8u
static scene_t user_sc[PS_USER];
static uint8_t user_has[PS_USER];

static struct {
    uint8_t page, trk, slot, cur, edited;
    int8_t oct;
    uint32_t keys;
    uint8_t full, live;
    uint32_t frames;
    uint32_t enc_ms[FM1_NENC];
    int8_t key_note[27];                  /* the note each held key plays (its octave as it was pressed) */
    char msg[24];
    uint32_t msg_ms;
    uint32_t band[15];
    uint8_t pr_cur, pr_edited;            /* (abyss.c's names) */
    uint8_t pat[PS_TRACKS], mtime, mscene, clr;   /* PATTERN page: each track's pattern, the glide time, the scene to glide to */
    uint8_t grp;                          /* the menu shown, and when it opened (its entrance) */
    uint32_t grp_ms, play_ms, rec_ms;
} ui;

static void say(const char *s) { uint32_t i; for (i = 0; s[i] && i < sizeof ui.msg - 1u; i++) ui.msg[i] = s[i]; ui.msg[i] = 0; ui.msg_ms = fm1_ms + 1400u; }
static char *put_u(char *b, uint32_t v) { char t[12]; int n = 0; do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v); while (n) *b++ = t[--n]; *b = 0; return b; }
static char *put_i(char *b, int32_t v) { if (v < 0) { *b++ = '-'; v = -v; } else if (v > 0) *b++ = '+'; return put_u(b, (uint32_t)v); }
static char *put_s(char *b, const char *s) { while (*s) *b++ = *s++; *b = 0; return b; }

static uint32_t scene_count(void) { return PS_NFACTORY + PS_USER; }
static void scene_load(uint32_t i)
{
    kq_reset = 1;
    if (i < PS_NFACTORY) sc = PS_FACTORY[i];
    else if (user_has[i - PS_NFACTORY]) sc = user_sc[i - PS_NFACTORY];
    else { sc = PS_FACTORY[0]; put_s(put_u(put_s(sc.name, "USER "), i - PS_NFACTORY + 1u), ""); }
    if (i < PS_NFACTORY) { uint32_t f; for (f = 0; f < 8u; f++) sc.fx[f] = PS_FACTORY_FX[i][f]; }
    else if (!sc.fx[FX_RMIX] && !sc.fx[FX_TONE]) { sc.fx[FX_RMIX] = 64; sc.fx[FX_TONE] = 127; }
    { uint32_t j; for (j = 0; j < PS_TRACKS; j++) { ui.pat[j] = (uint8_t)((i < PS_NFACTORY ? i : 0u) * PS_TRACKS + j); ps.mph[j].step = 0; } }
    ui.mscene = (uint8_t)(i < PS_NFACTORY ? i : 0u);
    ui.cur = (uint8_t)i; ui.edited = 0; ui.pr_cur = (uint8_t)i;
    ps.loop_n[0] = ps.loop_n[1] = ps.loop_n[2] = 0;
}

/* ---------------------------------------------------------------- the pages' values --- */
typedef struct { uint8_t *p; int16_t lo, hi; uint8_t fmt; const char *name; uint8_t md; } pv_t;   /* md: a matrix target (MD_COUNT none) */
enum { FM_NUM, FM_PCT, FM_LIST, FM_OCT, FM_SIGNED, FM_BPM, FM_NOTE, FM_ONOFF, FM_TRACK, FM_RATE, FM_SEC, FM_TURN, FM_PLUS1 };
static uint32_t morph_ms(void) { return 100u + (uint32_t)ui.mtime * ui.mtime * 10u / 16u; }   /* 0.1 .. 10 s */
static const char *const *pv_list;
static uint32_t pv_listn;
static const char *const RATE_NAME[8] = {"1/4", "1/4.", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T"};
static const char *const NOTE_NAME[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const CHORD_NAME[5] = {"TRIAD", "7TH", "SUS", "POWER", "WIDE"};
static const char *const TRK_NAME[4] = {"ALL", "TRACK 1", "TRACK 2", "TRACK 3"};
static const char *const OFFON[2] = {"OFF", "ON"};
static uint8_t dummy;

static pv_t pv(uint32_t pg, uint32_t k)
{
    inst_t *t = &sc.t[ui.trk];
    slot_t *s = &sc.slot[ui.slot % PS_SLOTS];
    pv_t r = {&dummy, 0, 0, FM_NUM, "", MD_COUNT};
    pv_list = 0; pv_listn = 0;
#define P(ptr, l, h, f, n, m) do { r.p = (ptr); r.lo = (l); r.hi = (h); r.fmt = (f); r.name = (n); r.md = (m); } while (0)
#define LST(arr, n) do { pv_list = (arr); pv_listn = (n); } while (0)
    switch (pg * 4u + k) {
    case PG_SCENE * 4 + 0: P(&sc.macro[0], 0, 127, FM_PCT, "KNOB 1", MD_COUNT); break;
    case PG_SCENE * 4 + 1: P(&sc.macro[1], 0, 127, FM_PCT, "KNOB 2", MD_COUNT); break;
    case PG_SCENE * 4 + 2: P(&sc.macro[2], 0, 127, FM_PCT, "KNOB 3", MD_COUNT); break;
    case PG_SCENE * 4 + 3: P(&sc.macro[3], 0, 127, FM_PCT, "KNOB 4", MD_COUNT); break;
    case PG_SOUND * 4 + 0: P(&t->src, 0, SRC_COUNT - 1, FM_LIST, "SOURCE", MD_COUNT); LST(SRC_NAME, SRC_COUNT); break;
    case PG_SOUND * 4 + 1: P(&t->table, 0, WT_TABLES - 1, FM_LIST, "TABLE", MD_COUNT); LST(WT_NAME, WT_TABLES); break;
    case PG_SOUND * 4 + 2: P(&t->morph, 0, 127, FM_PCT, "MORPH", MD_MORPH); break;
    case PG_SOUND * 4 + 3: P(&t->tone, 0, 127, FM_PCT, "TONE", MD_TONE); break;
    case PG_FILTER * 4 + 0: P(&t->cut, 0, 127, FM_PCT, "CUTOFF", MD_CUT); break;
    case PG_FILTER * 4 + 1: P(&t->res, 0, 127, FM_PCT, "RESON", MD_COUNT); break;
    case PG_FILTER * 4 + 2: P(&t->fenv, 0, 127, FM_PCT, "F ENV", MD_COUNT); break;
    case PG_FILTER * 4 + 3: P(&t->ratio, 0, 15, FM_NUM, "RATIO", MD_COUNT); break;
    case PG_SHAPE * 4 + 0: P(&t->atk, 0, 127, FM_PCT, "ATTACK", MD_COUNT); break;
    case PG_SHAPE * 4 + 1: P(&t->dec, 0, 127, FM_PCT, "DECAY", MD_COUNT); break;
    case PG_SHAPE * 4 + 2: P(&t->sus, 0, 127, FM_PCT, "SUST", MD_COUNT); break;
    case PG_SHAPE * 4 + 3: P(&t->rel, 0, 127, FM_PCT, "REL", MD_COUNT); break;
    case PG_VOICE * 4 + 0: P(&t->unison, 1, 3, FM_NUM, "UNISON", MD_COUNT); break;
    case PG_VOICE * 4 + 1: P(&t->detune, 0, 40, FM_NUM, "DETUNE", MD_DETUNE); break;
    case PG_VOICE * 4 + 2: P(&t->oct, 0, 4, FM_OCT, "OCTAVE", MD_PITCH); break;
    case PG_VOICE * 4 + 3: P(&t->level, 0, 127, FM_PCT, "LEVEL", MD_LEVEL); break;
    case PG_MOVE * 4 + 0: P(&t->path, 0, PATH_COUNT - 1, FM_LIST, "PATH", MD_COUNT); LST(PATH_NAME, PATH_COUNT); break;
    case PG_MOVE * 4 + 1: P(&t->speed, 0, 127, FM_PCT, "SPEED", MD_SPEED); break;
    case PG_MOVE * 4 + 2: P(&t->dist, 0, 127, FM_PCT, "DIST", MD_DIST); break;
    case PG_MOVE * 4 + 3: P(&t->spread, 0, 127, FM_PCT, "SPREAD", MD_PAN); break;
    case PG_MOVE2 * 4 + 0: P(&t->height, 0, 127, FM_SIGNED, "HEIGHT", MD_COUNT); break;
    case PG_MOVE2 * 4 + 1: P(&t->chaos, 0, 127, FM_PCT, "CHAOS", MD_COUNT); break;
    case PG_MOVE2 * 4 + 2: P(&t->room, 0, 127, FM_PCT, "ROOM", MD_ROOM); break;
    case PG_MOVE2 * 4 + 3: P(&t->glide, 0, 127, FM_PCT, "GLIDE", MD_COUNT); break;
    case PG_ARP * 4 + 0: P(&t->role, 0, ROLE_COUNT - 1, FM_LIST, "ROLE", MD_COUNT); LST(ROLE_NAME, ROLE_COUNT); break;
    case PG_ARP * 4 + 1: if (t->role == ROLE_PAD) { P(&t->chord, 0, 4, FM_LIST, "CHORD", MD_COUNT); LST(CHORD_NAME, 5); }
                          else { P(&t->rate, 0, 7, FM_RATE, t->role == ROLE_HIT ? "REPEAT" : "RATE", MD_COUNT); } break;
    case PG_ARP * 4 + 2: P(&t->live, 0, 127, FM_PCT, "DRIFT", MD_COUNT); break;
    case PG_ARP * 4 + 3: P(&t->gate, 0, 127, FM_PCT, "GATE", MD_COUNT); break;
    case PG_SPACE * 4 + 0: P(&sc.roomtype, 0, ROOM_COUNT - 1, FM_LIST, "ROOM", MD_COUNT); LST(ROOM_NAME, ROOM_COUNT); break;
    case PG_SPACE * 4 + 1: P(&sc.size, 0, 127, FM_PCT, "SIZE", MD_COUNT); break;
    case PG_SPACE * 4 + 2: P(&sc.doppler, 0, 127, FM_PCT, "DOPPL", MD_COUNT); break;
    case PG_SPACE * 4 + 3: P(&sc.fx[FX_RMIX], 0, 127, FM_PCT, "R MIX", MD_COUNT); break;
    case PG_FX * 4 + 0: P(&sc.fx[FX_DRIVE], 0, 127, FM_PCT, "DRIVE", MD_COUNT); break;
    case PG_FX * 4 + 1: P(&sc.fx[FX_ECHO], 0, 7, FM_LIST, "ECHO", MD_COUNT); LST(ECHO_NAME, 8); break;
    case PG_FX * 4 + 2: P(&sc.fx[FX_FEED], 0, 127, FM_PCT, "FEEDBK", MD_COUNT); break;
    case PG_FX * 4 + 3: P(&sc.fx[FX_EMIX], 0, 127, FM_PCT, "E MIX", MD_COUNT); break;
    case PG_MUSIC * 4 + 0: P(&sc.scale, 0, SC_N - 1, FM_LIST, "SCALE", MD_COUNT); LST(SC_NAME, SC_N); break;
    case PG_MUSIC * 4 + 1: P(&sc.root, 0, 11, FM_NOTE, "KEY", MD_COUNT); break;
    case PG_MUSIC * 4 + 2: P(&sc.bpm, 60, 200, FM_BPM, "TEMPO", MD_COUNT); break;
    case PG_MUSIC * 4 + 3: P(&sc.mode, 0, MODE_COUNT - 1, FM_LIST, "MODE", MD_COUNT); LST(MODE_NAME, MODE_COUNT); break;
    case PG_PATTERN * 4 + 0: P(&ui.pat[ui.trk], 0, PS_NPAT - 1, FM_PLUS1, "PATT", MD_COUNT); break;
    case PG_PATTERN * 4 + 1: P(&ui.mtime, 0, 127, FM_SEC, "GLIDE", MD_COUNT); break;
    case PG_PATTERN * 4 + 2: P(&ui.mscene, 0, PS_NFACTORY - 1, FM_PLUS1, "ALL TO", MD_COUNT); break;
    case PG_PATTERN * 4 + 3: P(&t->on, 0, 1, FM_ONOFF, "TRACK", MD_COUNT); break;
    case PG_REC * 4 + 0: P(&ps.bars, 1, 4, FM_NUM, "BARS", MD_COUNT); break;
    case PG_REC * 4 + 1: P(&ps.sel, 0, PS_TRACKS - 1, FM_PLUS1, "TRACK", MD_COUNT); break;
    case PG_REC * 4 + 2: P(&ui.clr, 0, 1, FM_TURN, "CLEAR", MD_COUNT); break;
    case PG_REC * 4 + 3: P(&sc.mode, 0, MODE_COUNT - 1, FM_LIST, "MODE", MD_COUNT); LST(MODE_NAME, MODE_COUNT); break;
    case PG_LFO1 * 4 + 0: case PG_LFO2 * 4 + 0: case PG_LFO3 * 4 + 0:
        P(&sc.lfo[pg - PG_LFO1].shape, 0, LW_COUNT - 1, FM_LIST, "SHAPE", MD_COUNT); LST(LW_NAME, LW_COUNT); break;
    case PG_LFO1 * 4 + 1: case PG_LFO2 * 4 + 1: case PG_LFO3 * 4 + 1:
        P(&sc.lfo[pg - PG_LFO1].rate, 0, 127, sc.lfo[pg - PG_LFO1].sync ? FM_RATE : FM_PCT, "RATE", MD_COUNT); break;
    case PG_LFO1 * 4 + 2: case PG_LFO2 * 4 + 2: case PG_LFO3 * 4 + 2:
        P(&sc.lfo[pg - PG_LFO1].sync, 0, 1, FM_ONOFF, "SYNC", MD_COUNT); break;
    case PG_LFO1 * 4 + 3: case PG_LFO2 * 4 + 3: case PG_LFO3 * 4 + 3: {   /* where it goes: the first slot it drives */
        uint32_t i;
        for (i = 0; i < PS_SLOTS; i++) if (sc.slot[i].src == MS_LFO1 + (pg - PG_LFO1) && sc.slot[i].amt != 64) break;
        if (i == PS_SLOTS) for (i = 0; i < PS_SLOTS; i++) if (sc.slot[i].amt == 64) { sc.slot[i].src = (uint8_t)(MS_LFO1 + pg - PG_LFO1); break; }
        if (i < PS_SLOTS) { P(&sc.slot[i].dst, 0, MD_COUNT - 1, FM_LIST, "TARGET", MD_COUNT); LST(MD_NAME, MD_COUNT); }
        break; }
    case PG_MATRIX * 4 + 0: P(&ui.slot, 0, PS_SLOTS - 1, FM_NUM, "SLOT", MD_COUNT); break;
    case PG_MATRIX * 4 + 1: P(&s->src, 0, MS_COUNT - 1, FM_LIST, "FROM", MD_COUNT); LST(MS_NAME, MS_COUNT); break;
    case PG_MATRIX * 4 + 2: P(&s->dst, 0, MD_COUNT - 1, FM_LIST, "TO", MD_COUNT); LST(MD_NAME, MD_COUNT); break;
    case PG_MATRIX * 4 + 3: P(&s->amt, 0, 127, FM_SIGNED, "AMOUNT", MD_COUNT); break;
    case PG_MATRIX2 * 4 + 0: P(&ui.slot, 0, PS_SLOTS - 1, FM_NUM, "SLOT", MD_COUNT); break;
    case PG_MATRIX2 * 4 + 1: P(&s->track, 0, 3, FM_LIST, "ON", MD_COUNT); LST(TRK_NAME, 4); break;
    case PG_MATRIX2 * 4 + 2: P(&sc.pair, 1, 2, FM_TRACK, "PAIR", MD_COUNT); break;
    case PG_MATRIX2 * 4 + 3: P(&t->on, 0, 1, FM_ONOFF, "TRACK", MD_COUNT); break;
    default: break;
    }
#undef P
#undef LST
    return r;
}
static const char *pv_label(uint32_t pg, uint32_t k) { return pv(pg, k).name; }
static void pv_text(uint32_t pg, uint32_t k, char *b)
{
    pv_t r = pv(pg, k);
    int32_t v = *r.p;
    switch (r.fmt) {
    case FM_PCT: put_u(b, (uint32_t)v * 100u / 127u); break;
    case FM_LIST: put_s(b, pv_list && (uint32_t)v < pv_listn ? pv_list[v] : "?"); break;
    case FM_OCT: put_i(b, v - 2); break;
    case FM_SIGNED: put_i(b, (v - 64) * 100 / 63); break;
    case FM_BPM: put_u(b, (uint32_t)v); break;
    case FM_NOTE: put_s(b, NOTE_NAME[v % 12]); break;
    case FM_ONOFF: put_s(b, OFFON[v ? 1 : 0]); break;
    case FM_TRACK: put_s(put_s(b, "T1+T"), "") ; b[4] = (char)('1' + v); b[5] = 0; break;
    case FM_RATE: put_s(b, RATE_NAME[(r.p == &sc.lfo[0].rate || r.p == &sc.lfo[1].rate || r.p == &sc.lfo[2].rate) ? (v >> 4) & 7 : v & 7]); break;
    case FM_SEC: { uint32_t ms = morph_ms(); b = put_u(b, ms / 1000u); *b++ = '.'; put_u(b, ms / 100u % 10u); break; }
    case FM_TURN: put_s(b, "TURN"); break;
    case FM_PLUS1: put_u(b, (uint32_t)v + 1u); break;
    default: put_u(b, (uint32_t)v + (r.p == &ui.slot ? 1u : 0u)); break;
    }
}
static void pv_turn(uint32_t pg, uint32_t k, int32_t s)
{
    pv_t r = pv(pg, k);
    int32_t span = r.hi - r.lo, v;
    if (!span) return;
    if (r.fmt == FM_RATE && (r.p == &sc.lfo[0].rate || r.p == &sc.lfo[1].rate || r.p == &sc.lfo[2].rate)) s *= 16;
    v = ps_clamp((int32_t)*r.p + s, r.lo, r.hi);
    if (r.fmt == FM_TURN) { loop_clear(ui.trk); say("LOOP CLEARED"); return; }
    if (r.p == &ui.pat[ui.trk] && ui.pat[ui.trk] == (uint8_t)v) return;
    *r.p = (uint8_t)v;
    if (r.p != &ui.slot) ui.edited = 1;
    if (pg >= PG_SOUND && pg <= PG_ARP) ps.mph[ui.trk].step = 0;          /* a hand on it stops a glide */
    if (r.p == &ui.pat[ui.trk]) ps_morph(ui.trk, &PS_FACTORY[v / PS_TRACKS].t[v % PS_TRACKS], morph_ms());
    if (r.p == &ui.mscene) {
        uint32_t j;
        for (j = 0; j < PS_TRACKS; j++) { ui.pat[j] = (uint8_t)(v * (int32_t)PS_TRACKS + (int32_t)j); ps_morph(j, &PS_FACTORY[v].t[j], morph_ms()); }
    }
}

/* ---------------------------------------------------------------- the keys and buttons --- */
static int32_t key_note(uint32_t i)                /* key i -> MIDI note in the scale */
{
    uint32_t k;
    for (k = 0; k < 16u; k++) if (WK[k] == i) return ps_degree_note((int32_t)k - 7 + ui.oct * (int32_t)SC_LEN[sc.scale % SC_N]);
    for (k = 0; k < 11u; k++) if (BK[k] == i) {    /* a black key: the white key to its left, an octave up */
        uint32_t w = 0, j;
        for (j = 0; j < 16u; j++) if (WK[j] < i) w = j;
        return ps_degree_note((int32_t)w - 7 + (int32_t)SC_LEN[sc.scale % SC_N] * (1 + ui.oct));
    }
    return 60;
}
static void key_down(uint32_t i, uint32_t vel) { int32_t n = key_note(i); ui.key_note[i] = (int8_t)n; ps_key_q(n, vel, 1); }
static void key_up(uint32_t i) { if (ui.key_note[i] >= 0) ps_key_q(ui.key_note[i], 0, 0); ui.key_note[i] = -1; }

static int scene_save(void);
static void track_button(uint32_t t)                 /* the track's button: pick it; again: its next sound page */
{
    if (ui.trk == t && ui.page >= PG_SOUND && ui.page <= PG_MOVE2) ui.page = ui.page == PG_MOVE2 ? PG_SOUND : (uint8_t)(ui.page + 1u);
    else { ui.trk = (uint8_t)t; if (!(ui.page >= PG_SOUND && ui.page <= PG_ARP) && ui.page != PG_PATTERN) ui.page = PG_SOUND; }
}
static void button(uint32_t b)
{
    switch (b) {
    case BT_OCTDN: if (ui.oct > -2) ui.oct--; break;
    case BT_OCTUP: if (ui.oct < 2) ui.oct++; break;
    case BT_FX: ui.page = ui.page == PG_FX ? PG_SPACE : PG_FX; break;
    case BT_SCL: track_button(0); break;
    case BT_ENV: track_button(1); break;
    case BT_GLO: track_button(2); break;
    case BT_HOME: ui.page = ui.page == PG_SCENE ? PG_MUSIC : PG_SCENE; break;
    case BT_EDIT: ps.mute ^= (uint8_t)(1u << ui.trk); say((ps.mute >> ui.trk) & 1u ? "MUTED" : "SOUNDING"); break;
    case BT_LFO: ui.page = ui.page >= PG_LFO1 && ui.page < PG_MATRIX2 ? (uint8_t)(ui.page + 1u) : PG_LFO1; break;
    case BT_ARP: ui.page = PG_ARP; break;
    case BT_PLAY:
        ui.play_ms = fm1_ms | 1u;
        ps.playing ^= 1u;
        if (ps.playing) { ps.tick_q16 = 0; ps.tick = 0; }
        else { uint32_t t; ps.rec = 0; for (t = 0; t < PS_TRACKS; t++) { uint32_t k; for (k = 0; k < 128u; k++) ps.loop_on[t][k] = 0; } kq_reset = 1; }
        break;
    case BT_REC:
        ui.page = PG_REC; ui.rec_ms = fm1_ms | 1u;
        if (sc.mode != MODE_REC) { sc.mode = MODE_REC; say("REC MODE"); }
        ps.rec ^= 1u;
        if (ps.rec && !ps.playing) { ps.playing = 1; ps.tick_q16 = 0; ps.tick = 0; }
        break;
    case BT_SEQ: ui.page = PG_PATTERN; break;
    case BT_SAVE: say(scene_save() ? "NOT SAVED" : "SAVED"); break;
    default: break;
    }
}

/* FM1 Pocket's MIXER, on MIDI channel 16 (as the other ROCKET firmwares): 20..22 the tracks' levels, 23 the echo's mix,
 * 24 the room's; 30..32 the tracks' mutes (64 and up); 40..42 their sends into the room; 61 the tempo, 60 + v BPM
 * (62: 128 + v) */
static int pocket_mix(uint32_t cc, uint32_t v)
{
    if (cc >= 20u && cc < 23u) sc.t[cc - 20u].level = (uint8_t)v;
    else if (cc == 23u) sc.fx[FX_EMIX] = (uint8_t)v;
    else if (cc == 24u) sc.fx[FX_RMIX] = (uint8_t)v;
    else if (cc >= 30u && cc < 33u) { if (v >= 64u) ps.mute |= (uint8_t)(1u << (cc - 30u)); else ps.mute &= (uint8_t)~(1u << (cc - 30u)); }
    else if (cc >= 40u && cc < 43u) sc.t[cc - 40u].room = (uint8_t)v;
    else if (cc == 61u || cc == 62u) sc.bpm = (uint8_t)((cc == 61u ? 60u : 128u) + v > 200u ? 200u : (cc == 61u ? 60u : 128u) + v);
    else return 0;
    ui.full = 1;
    return 1;
}
static void midi_poll(void)
{
    if (midi_in_overflow) { mi_r = mi_w; midi_in_overflow = 0; kq_reset = 1; return; }
    while (mi_r != mi_w) {
        uint32_t pkt = midi_in_q[mi_r % MQ], s = (pkt >> 8) & 0xFFu, st = s & 0xF0u;
        uint32_t d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24 & 0x7Fu;
        mi_r++;
        if (s == 0xFAu) { ps.playing = 1; ps.tick_q16 = 0; ps.tick = 0; continue; }
        if (s == 0xFCu) { ps.playing = 0; continue; }
        if (s == 0xBFu && pocket_mix(d1, d2)) continue;            /* (channel 16: FM1 Pocket's MIXER) */
        if (st == 0x90u && d2) ps_key_q(ps_snap((int32_t)d1), d2, 1);
        else if (st == 0x80u || st == 0x90u) ps_key_q(ps_snap((int32_t)d1), 0, 0);
        else if (st == 0xB0u && d1 >= 20u && d1 < 24u) { sc.macro[d1 - 20u] = (uint8_t)d2; }   /* CC 20..23: the four knobs */
    }
}

static void ui_poll(void)
{
    uint32_t i, keys = fm1_in.notes, d = keys ^ ui.keys, rel = 0, pressed;
    for (i = 0; d && i < 27u; i++)
        if ((d >> i) & 1u) { if ((keys >> i) & 1u) key_down(i, 110u); else key_up(i); }
    ui.keys = keys;
    pressed = fm1_input_edges(&rel);
    for (i = 0; i < 14u; i++) if ((pressed >> i) & 1u) button(i);
    for (i = 0; i < FM1_NENC; i++) {
        int32_t s = fm1_enc_take(i);
        uint32_t now = fm1_ms, dt;
        if (!s) continue;
        if (i == EN_SELECT) { ui.page = (uint8_t)((ui.page + (s > 0 ? 1u : PG_COUNT - 1u)) % PG_COUNT); continue; }
        if (i == EN_ALGO) { ui.trk = (uint8_t)((ui.trk + (s > 0 ? 1u : PS_TRACKS - 1u)) % PS_TRACKS); continue; }
        if (i == EN_PRESETS) { scene_load((ui.cur + (s > 0 ? 1u : scene_count() - 1u)) % scene_count()); continue; }
        dt = now - ui.enc_ms[i];
        ui.enc_ms[i] = now;
        if (dt < 40u) s *= 4; else if (dt < 90u) s *= 2;
        pv_turn(ui.page, i - EN_K1, s);
    }
    midi_poll();
}
static void gfx_poll(void) { if (ui.live) ui_poll(); }

/* ---------------------------------------------------------------- lights --- */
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
        if (i == BT_SCL || i == BT_ENV || i == BT_GLO) {
            uint32_t t = i == BT_SCL ? 0u : i == BT_ENV ? 1u : 2u;
            m = (ps.mute >> t) & 1u ? LED_OFF : t == ui.trk ? LED_ON : LED_DIM;
        } else if (i == BT_PLAY) m = ps.playing ? LED_ON : LED_DIM;
        else if (i == BT_REC) m = ps.rec ? LED_BREATH : LED_DIM;
        else if (i == BT_ARP) m = ui.page == PG_ARP ? LED_ON : LED_DIM;
        else if (i == BT_FX) m = ui.page == PG_FX || ui.page == PG_SPACE ? LED_ON : LED_DIM;
        else if (i == BT_SEQ) m = ui.page == PG_PATTERN ? LED_ON : ps.mph[0].step || ps.mph[1].step || ps.mph[2].step ? LED_BREATH : LED_DIM;
        else if (i == BT_SAVE) m = ui.edited ? LED_BREATH : LED_DIM;
        else if (i == BT_LFO) m = ui.page >= PG_LFO1 && ui.page <= PG_MATRIX2 ? LED_ON : LED_DIM;
        else if (i == BT_HOME) m = ui.page <= PG_MUSIC ? LED_ON : LED_DIM;
        else if (i == BT_EDIT) m = (ps.mute >> ui.trk) & 1u ? LED_BREATH : LED_DIM;
        led_set(i, m);
    }
    for (i = 0; i < 27u; i++) {
        uint32_t m = (ui.keys >> i) & 1u ? LED_ON : LED_OFF, k;
        for (k = 0; k < 16u; k++) if (WK[k] == i && (k == 7u || k == 0u || k == 14u)) m = m == LED_ON ? LED_ON : LED_DIM;   /* the roots */
        led_set(14u + i, m);
    }
}

/* ---------------------------------------------------------------- the screen --- */
/* pixel art after Leira PixelFX's look: a night-blue grid, a thin pink frame, sounds as glowing pixel stars
 * over a ground seen at a slant, each with its dotted drop to the ground, sparks behind it, a splash where it starts;
 * the notes of one track joined like a constellation; the LFOs as living waves in their colours, and whatever an
 * LFO moves rings in that colour.  The four knobs' names and values are always at the bottom. */
#include "ps_pix.h"
#define P_BG RGB(0x0A, 0x0F, 0x1E)
#define P_GRID RGB(0x11, 0x19, 0x2E)
#define P_RING RGB(0x24, 0x34, 0x5E)
#define P_FRAME RGB(0xFF, 0x4F, 0xA6)
#define P_CYAN RGB(0x3F, 0xE0, 0xFF)
#define P_WHITE RGB(0xF4, 0xF8, 0xFF)
#define P_DIM RGB(0x5E, 0x6E, 0x96)
#define FX0 4
#define FY0 22
#define FX1 235
#define FY1 186
#define CX 120
#define CY 132                                      /* you: the ground's middle */
static const char *const SCENE_UA[PS_NFACTORY] = {"ПАРОПЛАВ", "ФОРМУЛА 1", "НІНДЗЯ", "ПЛАЗМА", "ХУРТОВИНА", "ПІАНО ЗДАЛЕКУ",
                                                  "КУЛІ", "СВІТЛЯКИ", "СОБОР", "ГЛИБИНА", "ПТАХИ", "ОБРІЙ"};
static uint32_t rnd_s = 0x9E3779B9u;
static uint32_t rnd(void) { rnd_s ^= rnd_s << 13; rnd_s ^= rnd_s >> 17; rnd_s ^= rnd_s << 5; return rnd_s; }

/* the big font: Pixelify Sans, UTF-8 (the Ukrainian capitals; small letters drawn as capitals), each pixel s x s */
static uint32_t pxf_next(const char **s)
{
    const uint8_t *p = (const uint8_t *)*s;
    uint32_t c = p[0], u;
    static const char CY_ORD[] = "АБВГҐДЕЄЖЗИІЇЙКЛМНОПРСТУФХЦЧШЩЬЮЯ";
    if (c < 0x80u) { *s += 1; return c >= 32u && c < 127u ? c - 32u : '?' - 32u; }
    if ((c & 0xE0u) != 0xC0u || !p[1]) { *s += 1; return '?' - 32u; }
    u = (c & 31u) << 6 | (p[1] & 63u);
    *s += 2;
    if (u >= 0x430u && u <= 0x44Fu) u -= 0x20u;                  /* а..я -> А..Я */
    if (u == 0x456u) u = 0x406u;                                  /* і ї є ґ */
    else if (u == 0x457u) u = 0x407u;
    else if (u == 0x454u) u = 0x404u;
    else if (u == 0x491u) u = 0x490u;
    {
        const uint8_t *q = (const uint8_t *)CY_ORD;
        uint32_t i;
        for (i = 0; i < PXF_NCYR; i++, q += 2) if ((uint32_t)((q[0] & 31u) << 6 | (q[1] & 63u)) == u) return 95u + i;
    }
    return '?' - 32u;
}
static int32_t pxf_w(const char *s, int32_t sc2)
{
    int32_t w = 0;
    while (*s) { uint32_t g = pxf_next(&s); w += ((int32_t)PXF_W[g] + 1) * sc2; }
    return w ? w - sc2 : 0;
}
static int32_t pxf(int32_t x, int32_t y, const char *s, int32_t sc2, uint16_t c)   /* y: the capitals' top */
{
    while (*s) {
        uint32_t g = pxf_next(&s), j, i;
        for (j = 0; j < PXF_H; j++) {
            uint32_t r = PXF_R[g][j];
            for (i = 0; r; i++, r >>= 1)
                if (r & 1u) gfx_fill(x + (int32_t)i * sc2, y + ((int32_t)j - PXF_CAP) * sc2, sc2, sc2, c);
        }
        x += ((int32_t)PXF_W[g] + 1) * sc2;
    }
    return x;
}
/* the small font: 3x5, each pixel 2x2 (6x10, 8 a letter) */
static int32_t pxs_w(const char *s) { int32_t n = 0; while (s[n]) n++; return n ? n * 8 - 2 : 0; }
static int32_t pxs(int32_t x, int32_t y, const char *s, uint16_t c)
{
    for (; *s; s++, x += 8) {
        uint32_t ch = (uint8_t)*s, b, i;
        if (ch >= 'a' && ch <= 'z') ch -= 32u;
        b = ch >= 32u && ch < 96u ? PXS[ch - 32u] : PXS['?' - 32];
        for (i = 0; i < 15u; i++) if ((b >> i) & 1u) gfx_fill(x + (int32_t)(i % 3u) * 2, y + (int32_t)(i / 3u) * 2, 2, 2, c);
    }
    return x;
}
static void pxs_fit(int32_t x, int32_t y, const char *s, int32_t w, uint16_t c)
{
    char t[16];
    uint32_t n = 0;
    while (s[n] && n < sizeof t - 1u && (int32_t)(n + 1u) * 8 - 2 <= w) { t[n] = s[n]; n++; }
    t[n] = 0;
    pxs(x, y, t, c);
}
static void glow_px(int32_t x, int32_t y, uint16_t c, uint32_t a)
{
    if (x < FX0 + 1 || y < FY0 + 1 || x >= FX1 || y >= FY1) return;
    gfx_blend(&fb[(uint32_t)y * W + (uint32_t)x], c, a > 15u ? 15u : a);
}
static void dot_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c, uint32_t a, uint32_t every)
{
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0, sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int32_t e = dx + dy, n = 0;
    for (;;) {
        if (!(n++ % (int32_t)every)) glow_px(x0, y0, c, a);
        if (x0 == x1 && y0 == y1) break;
        { int32_t e2 = 2 * e; if (e2 >= dy) { e += dy; x0 += sx; } if (e2 <= dx) { e += dx; y0 += sy; } }
    }
}
static void dot_ellipse(int32_t cx, int32_t cy, int32_t rx, int32_t ry, uint32_t n, uint32_t rot, uint16_t c, uint32_t a)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        uint32_t ph = (i * 1024u / n + rot) & 1023u;
        glow_px(cx + (int32_t)AB_SINE[(ph + 256u) & 1023u] * rx / 32767, cy + (int32_t)AB_SINE[ph] * ry / 32767, c, a);
    }
}
static void star(int32_t x, int32_t y, uint16_t c, int32_t big, uint32_t tw)  /* a glowing pixel star */
{
    int32_t i, j;
    for (j = -3; j <= 3; j++) for (i = -3; i <= 3; i++) {
        int32_t d = i * i + j * j;
        if (d <= 9) glow_px(x + i, y + j, c, (uint32_t)(big ? 6 - d * 2 / 3 : 4 - d / 2) & 15u);
    }
    glow_px(x, y, P_WHITE, 15); if (big) { glow_px(x + 1, y, P_WHITE, 12); glow_px(x, y + 1, P_WHITE, 12); glow_px(x + 1, y + 1, P_WHITE, 9); }
    for (i = 2; i <= 2 + (int32_t)tw; i++) {                    /* its twinkle: a cross */
        uint32_t a = (uint32_t)(12 - i * 2);
        glow_px(x + i + big, y, P_WHITE, a); glow_px(x - i, y, P_WHITE, a);
        glow_px(x, y + i + big, P_WHITE, a); glow_px(x, y - i, P_WHITE, a);
    }
}
static int32_t rad_px(int32_t q8m)                 /* metres Q8 -> pixels from you (near opens up, far crowds in) */
{
    int32_t r = q8m < 0 ? 0 : q8m;
    return (int32_t)((int64_t)104 * r / (r + 1100));
}
static void ground(const voice_t *w, int32_t *gx, int32_t *gy, int32_t *h)   /* where it stands on the ground, its height */
{
    uint32_t dd = (uint32_t)(((int64_t)w->x * w->x + (int64_t)w->y * w->y) >> 4);
    int32_t d = (int32_t)ps_isqrt(dd) * 4 + 1, r = rad_px(d);
    *gx = CX + (int32_t)((int64_t)w->x * r / d);
    *gy = CY - (int32_t)((int64_t)w->y * r / d) * 2 / 5;       /* the ground at a slant: depth squeezed */
    *h = ps_clamp(w->z / 40, -10, 60) + 6;
}
static int32_t lfo_drive(uint32_t l, uint32_t tr, uint32_t md)   /* how much LFO l (or knob, l >= 3) drives this target */
{
    uint32_t i;
    int32_t sum = 0;
    for (i = 0; i < PS_SLOTS; i++) {
        const slot_t *s = &sc.slot[i];
        uint32_t src = l < 3u ? MS_LFO1 + l : MS_M1 + (l - 3u);
        if (s->src == src && (md == MD_COUNT || s->dst == md) && s->amt != 64 && (!s->track || s->track == tr + 1u))
            sum += (int32_t)s->amt - 64;
    }
    return sum;
}

/* sparks and splashes */
#define NSPK 120
#define NSPL 10
static struct { int16_t x, y, vx, vy; uint8_t life, max; uint16_t c; } spk[NSPK];
static struct { int16_t x, y; uint8_t r, life; uint16_t c; } spl[NSPL];
static uint8_t spk_i, spl_i, v_was[PS_VOICES];
static uint16_t lfo_hist[PS_LFOS][32];
static uint8_t lfo_hi;
static void spark(int32_t x, int32_t y, int32_t vx, int32_t vy, uint32_t life, uint16_t c)
{
    uint32_t i = spk_i++ % NSPK;
    spk[i].x = (int16_t)(x * 16); spk[i].y = (int16_t)(y * 16); spk[i].vx = (int16_t)vx; spk[i].vy = (int16_t)vy;
    spk[i].life = spk[i].max = (uint8_t)life; spk[i].c = c;
}
static uint16_t lighter(uint16_t c)                 /* halfway to white, in RGB565 */
{
    uint32_t r = c >> 11, g = (c >> 5) & 63u, b = c & 31u;
    return (uint16_t)(((r + 31u) / 2u) << 11 | ((g + 63u) / 2u) << 5 | (b + 31u) / 2u);
}

/* ---- each menu's own picture, drawn in the frame behind the sounds; its entrance the first 0.6 s ---- */
static int8_t arp_hist[8];
static uint8_t arp_hn;
static int32_t isin(uint32_t ph) { return AB_SINE[ph & 1023u]; }                 /* 1024 a turn, Q15 */
static void draw_menu(uint32_t g, uint32_t age, uint32_t now, const uint16_t *T_C, const uint16_t *L_C)
{
    int32_t i, j;
    uint32_t k, ent = age < 600u ? 600u - age : 0u;              /* the entrance's strength, 600 .. 0 */
    switch (g) {
    case G_HOME:
        if (ui.page == PG_MUSIC) {                               /* the scale: twelve stars round the portal, its notes lit */
            for (k = 0; k < 12u; k++) {
                uint32_t ph = k * 1024u / 12u - 256u;
                int32_t x = CX + isin(ph + 256u) * 84 / 32767, y = CY + isin(ph) * 32 / 32767 - 18;
                uint32_t deg = (k + 12u - sc.root % 12u) % 12u, in = 0, n, snd = 0;
                for (n = 0; n < SC_LEN[sc.scale % SC_N]; n++) if (SC[sc.scale % SC_N][n] == deg) in = 1;
                for (n = 0; n < PS_VOICES; n++) if (ps.v[n].on && ps.v[n].note % 12u == k) snd = 1;
                if (snd) star(x, y, P_WHITE, 1, 2);
                else if (in) star(x, y, deg ? P_CYAN : P_FRAME, 0, (now / 200u + k) % 7u == 0u);
                else glow_px(x, y, P_RING, 15);
            }
        } else {                                                 /* the constellation falling into the portal */
            for (k = 0; k < 5u; k++) {
                int32_t x = 40 + (int32_t)k * 40, len = 70;
                int32_t y = FY0 + 22 + (int32_t)((now / (14u + k * 3u) + k * 53u) % 120u);
                uint32_t a = ent ? 15u : 6u;
                for (j = 2; j < 9; j++) glow_px(x, y - j * 5, P_CYAN, a > (uint32_t)j ? a - (uint32_t)j : 1u);
                if (y < CY + 20) star(x, y, k & 1u ? P_CYAN : P_WHITE, 0, (now / 120u + k) % 3u);
                else dot_ellipse(x, CY + 20, 8 + (y - CY - 20) / 3, 2 + (y - CY - 20) / 12, 14, now, P_CYAN, 8);
                (void)len;
            }
        }
        break;
    case G_SOUND: {                                              /* the sound's own picture across the frame's top */
        const inst_t *in = &sc.t[ui.trk];
        uint16_t c = T_C[ui.trk];
        int32_t y0 = FY0 + 46;
        if (ui.page == PG_SOUND || ui.page == PG_VOICE) {       /* the wave, (with VOICE) its unison copies beside */
            uint32_t fr = (uint32_t)in->morph * (WT_FR - 1u) / 127u, u;
            for (u = 0; u < (ui.page == PG_VOICE ? in->unison : 1u); u++)
                for (k = 0; k < 64u; k++) {
                    uint32_t ph = (k * 4u + now / 8u * (in->src == SRC_WT ? 0u : 1u) + u * in->detune * 3u) & 255u;
                    int32_t v = ps_wt[in->table % WT_TABLES][0][fr][ph];
                    glow_px(FX0 + 20 + (int32_t)k * 3 + (int32_t)u * 2, y0 - v * 16 / 32767 + (int32_t)u * 3, c, 14u - u * 4u);
                }
        } else if (ui.page == PG_FILTER) {                        /* the filter's curve, its peak at the cutoff */
            int32_t cx2 = FX0 + 20 + in->cut * 190 / 127;
            for (i = 0; i < 190; i += 2) {
                int32_t x = FX0 + 20 + i, d = x - cx2, y = d < 0 ? 0 : d * d / 60;
                if (d > -10 && d < 10) y -= (in->res * (100 - d * d)) / 640;
                glow_px(x, y0 - 8 + ps_clamp(y, -24, 30), c, 14);
            }
        } else if (ui.page == PG_SHAPE) {                         /* the envelope, a spark running along it */
            int32_t xa = FX0 + 20 + in->atk * 50 / 127, xd = xa + 6 + in->dec * 50 / 127, ys = y0 + 14 - in->sus * 28 / 127, xs = xd + 40;
            int32_t xr = xs + 6 + in->rel * 50 / 127, yb = y0 + 14, yt = y0 - 14;
            dot_line(FX0 + 20, yb, xa, yt, c, 14, 2); dot_line(xa, yt, xd, ys, c, 14, 2);
            dot_line(xd, ys, xs, ys, c, 14, 2); dot_line(xs, ys, xr, yb, c, 14, 2);
            i = (int32_t)(now / 6u % (uint32_t)(xr - FX0 - 20)) + FX0 + 20;
            star(i, i < xa ? yb - (yb - yt) * (i - FX0 - 20) / (xa - FX0 - 19) : i < xd ? yt + (ys - yt) * (i - xa) / (xd - xa + 1) : i < xs ? ys : ys + (yb - ys) * (i - xs) / (xr - xs + 1), P_WHITE, 0, 1);
        } else {                                                  /* MOVE: the path the sounds will take, as ghost dots */
            int32_t r = 20 + in->dist * 70 / 127;
            switch (in->path % PATH_COUNT) {
            case PATH_ORBIT: dot_ellipse(CX, CY, r, r * 2 / 5, 40, now / 3u, c, 10); break;
            case PATH_PASS: for (i = -100; i <= 100; i += 6) glow_px(CX + i, CY - r * 2 / 5 + (i * i) / 900, c, 10); break;
            case PATH_COME: case PATH_LEAVE:
                for (i = 0; i < 12; i++) { int32_t f = (i * 8 + (int32_t)(now / 20u)) % 96; if (in->path == PATH_LEAVE) f = 95 - f; glow_px(CX, CY - 60 + f * 60 / 96, c, (uint32_t)(4 + f / 8)); }
                break;
            case PATH_BURST: for (k = 0; k < 8u; k++) dot_line(CX, CY, CX + isin(k * 128u + 256u) * r / 32767, CY + isin(k * 128u) * r * 2 / 5 / 32767, c, 8, 3); break;
            case PATH_SWARM: for (k = 0; k < 24u; k++) glow_px(CX + (int32_t)(rnd() % (uint32_t)(2 * r)) - r, CY - 20 + (int32_t)(rnd() % 30u) - 15, c, 9); break;
            case PATH_RISE: for (i = 0; i < 14; i++) glow_px(CX + 30, CY - i * 5 - (int32_t)(now / 30u % 5u), c, (uint32_t)(14 - i)); break;
            default: dot_ellipse(CX, CY - 20, 6, 6, 12, now / 4u, c, 12); break;
            }
        }
        break; }
    case G_ARP: {                                                /* stairs: the arp's last notes as steps, a meteor on the newest */
        int32_t lo = 127;
        for (k = 0; k < arp_hn && k < 8u; k++) if (arp_hist[k] < lo) lo = arp_hist[k];
        for (k = 0; k < 8u && k < arp_hn; k++) {
            uint32_t idx = (arp_hn - 1u - k) & 7u;              /* newest on the right */
            int32_t x = FX1 - 30 - (int32_t)k * 24, h = 6 + (arp_hist[idx] - lo) * 3;
            for (i = 0; i < 16; i += 2) glow_px(x + i, CY + 10 - h, T_C[ui.trk], k ? 8u : 15u);
            for (j = 0; j < h; j += 3) glow_px(x, CY + 10 - j, T_C[ui.trk], 5);
            if (!k) star(x + 8, CY + 4 - h, P_WHITE, 1, (now / 80u) % 3u);
        }
        break; }
    case G_FX:
        if (ui.page == PG_FX) {
            uint32_t n = sc.fx[FX_DRIVE] / 8u, per = (uint32_t)ECHO_Q[sc.fx[FX_ECHO] & 7u] * 60000u / (TPB * (sc.bpm ? sc.bpm : 120u));
            for (k = 0; k < n + (ent ? 10u : 0u); k++)             /* the drive: embers rising */
                spark(FX0 + 10 + (int32_t)(rnd() % 210u), FY1 - 18, (int32_t)(rnd() % 7u) - 3, -(int32_t)(rnd() % 20u) - 8, 12u + rnd() % 10u,
                      (rnd() & 1u) ? RGB(0xFF, 0x9A, 0x3C) : RGB(0xFF, 0x50, 0x30));
            if (sc.fx[FX_EMIX])                                    /* the echo: rings at its time, as many as it feeds back */
                for (k = 0; k < 1u + sc.fx[FX_FEED] / 24u; k++) {
                    uint32_t t2 = (now + k * per) % (per * (1u + sc.fx[FX_FEED] / 24u));
                    int32_t r = 10 + (int32_t)(t2 * 90u / (per * (1u + sc.fx[FX_FEED] / 24u)));
                    dot_ellipse(CX, CY, r, r * 2 / 5, 32, 0, P_CYAN, (uint32_t)(4 + sc.fx[FX_EMIX] / 16) - (uint32_t)(r / 20));
                }
        } else {                                                  /* the room: its walls by kind, its size */
            int32_t r = 50 + sc.size * 50 / 127;
            switch (sc.roomtype % ROOM_COUNT) {
            case ROOM_WATER:
                for (j = 0; j < 4; j++) for (i = -r; i <= r; i += 3) glow_px(CX + i, CY + 8 + j * 7 + isin((uint32_t)(i * 12) + now / 2u + (uint32_t)j * 200u) * 2 / 32767, P_CYAN, (uint32_t)(10 - j * 2));
                break;
            case ROOM_TUNNEL:
                for (k = 0; k < 6u; k++) { int32_t x = FX0 + 6 + (int32_t)k * 44; dot_line(x, FY1 - 18, CX + (x - CX) / 6, CY - 40, P_RING, 15, 3); }
                for (k = 0; k < 3u; k++) { int32_t s2 = (int32_t)((now / 20u + k * 20u) % 60u); dot_ellipse(CX, CY - 40 + s2, 10 + s2 * 2, 4 + s2, 28, 0, P_DIM, 6); }
                break;
            case ROOM_HALL: case ROOM_CATHEDRAL: {
                int32_t tall = sc.roomtype == ROOM_CATHEDRAL ? 90 : 50;
                for (k = 0; k < 4u; k++) {
                    int32_t x = CX - r + (int32_t)k * (2 * r / 3);
                    for (j = 0; j < tall; j += 4) glow_px(x, CY + 10 - j, P_RING, 15);
                    if (k < 3u) for (i = 0; i <= 16; i++) glow_px(x + i * (r / 3) * 2 / 16 / 1, CY + 10 - tall - isin((uint32_t)i * 32u) * 12 / 32767, P_DIM, 9);
                }
                break; }
            default:                                              /* FIELD: a horizon, grass swaying */
                for (i = FX0 + 4; i < FX1 - 4; i += 4) glow_px(i, CY - 34, P_RING, 15);
                for (i = FX0 + 8; i < FX1 - 8; i += 7) glow_px(i + isin(now / 3u + (uint32_t)i * 9u) * 2 / 32767, CY + 30 + (i % 5), RGB(0x3A, 0x9A, 0x5A), 10);
                break;
            }
        }
        break;
    case G_LFO:
        if (ui.page <= PG_LFO3) {                                /* the LFO across the whole frame, a comet at its head */
            uint32_t l = ui.page - PG_LFO1, s2;
            int32_t px = -1, py = 0;
            for (s2 = 0; s2 < 32u; s2++) {
                int32_t v = (int32_t)lfo_hist[l][(lfo_hi + 1u + s2) & 31u] - 32768;
                int32_t x = FX0 + 14 + (int32_t)s2 * 6, y = CY - 18 - v * 40 / 32768;
                if (sc.lfo[l].shape == LW_SH && px >= 0) { if (y != py) dot_line(px, py, px, y, P_WHITE, (rnd() & 1u) ? 14u : 6u, 1); }
                else if (px >= 0) dot_line(px, py, x, y, L_C[l], 4u + s2 / 3u, 2);
                px = x; py = y;
            }
            star(px, py, L_C[l], 1, (now / 70u) % 3u);
        } else {                                                  /* the MATRIX: threads from each source to the tracks it moves */
            for (k = 0; k < 7u; k++) {
                int32_t sx = FX0 + 16, sy = FY0 + 36 + (int32_t)k * 16;
                uint16_t c = k < 3u ? L_C[k] : P_WHITE;
                uint32_t t, n2;
                glow_px(sx, sy, c, 15); glow_px(sx + 1, sy, c, 15); glow_px(sx, sy + 1, c, 15); glow_px(sx + 1, sy + 1, c, 15);
                for (t = 0; t < PS_TRACKS; t++) {
                    if (!lfo_drive(k, t, MD_COUNT)) continue;
                    for (n2 = 0; n2 < PS_VOICES; n2++) if (ps.v[n2].on && ps.v[n2].track == t) break;
                    if (n2 < PS_VOICES) { int32_t gx, gy, h; ground(&ps.v[n2], &gx, &gy, &h); dot_line(sx, sy, gx, gy - h, c, 9, 3); }
                    else dot_line(sx, sy, FX1 - 20, FY0 + 50 + (int32_t)t * 30, c, 5, 4);
                }
            }
        }
        break;
    case G_SEQ:                                                  /* the patterns: a ring each, filling as the glide goes */
        for (k = 0; k < PS_TRACKS; k++) {
            int32_t r = 22 + (int32_t)k * 10;
            uint32_t fill = ps.mph[k].step ? ps.mph[k].pos * 40u / 65536u : 40u, n;
            for (n = 0; n < 40u; n++) {
                uint32_t ph = n * 1024u / 40u + now / (4u + k * 2u);
                glow_px(CX + isin(ph + 256u) * r / 32767, CY + isin(ph) * r * 2 / 5 / 32767, T_C[k], n < fill ? (ps.mph[k].step ? 15u : 7u) : 2u);
            }
            if (ps.mph[k].step && (rnd() & 1u)) {               /* a glide: sparks spiral out */
                uint32_t ph = rnd() & 1023u;
                spark(CX + isin(ph + 256u) * r / 32767, CY + isin(ph) * r * 2 / 5 / 32767, isin(ph + 256u) / 2000, -10, 14, lighter(T_C[k]));
            }
        }
        break;
    case G_REC: default: {                                       /* the loop: a clock round the portal, its notes on it */
        uint32_t lt = loop_ticks(), t, n;
        int32_t rx = 92, ry = 36;
        for (n = 0; n < 64u; n++) glow_px(CX + isin(n * 16u + 256u) * rx / 32767, CY + isin(n * 16u) * ry / 32767, ps.rec ? C_RED : P_RING, n % 16u ? 8u : 15u);
        for (t = 0; t < PS_TRACKS; t++)
            for (n = 0; n < ps.loop_n[t]; n++) {
                uint32_t ph = (uint32_t)ps.loop[t][n].tick * 1024u / lt - 256u;
                int32_t rr = rx - 6 - (int32_t)t * 5;
                star(CX + isin(ph + 256u) * rr / 32767, CY + isin(ph) * rr * 2 / 5 / 32767, T_C[t], 0, 0);
            }
        if (ps.playing) {
            uint32_t ph = (ps.tick % lt) * 1024u / lt - 256u;
            dot_line(CX, CY, CX + isin(ph + 256u) * rx / 32767, CY + isin(ph) * ry / 32767, ps.rec ? C_RED : P_CYAN, 12, 2);
        }
        break; }
    }
    if (ent) {                                                   /* the entrance: a ring flies out from you in the menu's colour */
        static const uint16_t GC[7] = {RGB(0x3F, 0xE0, 0xFF), RGB(0x5C, 0xC8, 0xFF), RGB(0xFF, 0xD2, 0x4A), RGB(0xFF, 0x9A, 0x3C),
                                       RGB(0x4D, 0xFF, 0xB0), RGB(0xB0, 0x7C, 0xFF), RGB(0xE8, 0x20, 0x2A)};
        int32_t r = (int32_t)(600u - ent) / 4;
        dot_ellipse(CX, CY, 8 + r, 3 + r * 2 / 5, 48, now, GC[g % 7u], ent / 40u);
        dot_ellipse(CX, CY, 4 + r / 2, 2 + r / 5, 24, 1023u - now, P_WHITE, ent / 50u);
    }
}

static void draw(void)
{
    char b[32], *q;
    uint32_t k, t, now = fm1_ms;
    int32_t i, gxs[PS_VOICES], gys[PS_VOICES], hs[PS_VOICES];
    static const uint16_t T_C[PS_TRACKS] = {RGB(0x5C, 0xC8, 0xFF), RGB(0xFF, 0xD2, 0x4A), RGB(0xFF, 0x5C, 0x8A)};
    static const uint16_t L_C[PS_LFOS] = {RGB(0x4D, 0xFF, 0xB0), RGB(0xB0, 0x7C, 0xFF), RGB(0xFF, 0x9A, 0x3C)};
    if (page_group(ui.page) != ui.grp || !ui.grp_ms) { ui.grp = (uint8_t)page_group(ui.page); ui.grp_ms = now | 1u; }
    /* the night and its grid */
    gfx_fill(0, 0, W, H, P_BG);
    for (i = 8; i < (int32_t)W; i += 16) { gfx_fill(i, FY0, 1, FY1 - FY0, P_GRID); }
    for (i = FY0 + 6; i < FY1; i += 16) gfx_fill(FX0, i, FX1 - FX0, 1, P_GRID);
    /* the top line: mode / key / tempo, as the reference's small cyan line; the tracks on the right */
    q = put_s(b, ps.rec ? "REC" : MODE_NAME[sc.mode]); q = put_s(q, " "); q = put_s(q, NOTE_NAME[sc.root % 12]); q = put_s(q, " ");
    { const char *sn = SC_NAME[sc.scale % SC_N]; uint32_t n; for (n = 0; n < 3u && sn[n]; n++) *q++ = sn[n]; *q = 0; }
    q = put_s(q, " "); put_u(q, sc.bpm);
    pxs(6, 6, b, ps.rec ? C_RED : P_CYAN);
    if (ps.playing) gfx_fill(6, 18, (int32_t)(140u * (ps.tick % loop_ticks()) / loop_ticks()), 1, ps.rec ? C_RED : P_CYAN);
    for (t = 0; t < PS_TRACKS; t++) {
        static const char RS[ROLE_COUNT] = {'P', 'A', 'L', 'H'};
        int32_t x = 166 + (int32_t)t * 24;
        uint32_t mut = (ps.mute >> t) & 1u || !sc.t[t].on;
        uint16_t c = mut ? P_RING : T_C[t];
        char nb[3] = {(char)('1' + t), RS[sc.t[t].role % ROLE_COUNT], 0};
        if (t == ui.trk) { gfx_fill(x - 3, 2, 21, 1, P_FRAME); gfx_fill(x - 3, 19, 21, 1, P_FRAME); gfx_fill(x - 3, 3, 1, 16, P_FRAME); gfx_fill(x + 17, 3, 1, 16, P_FRAME); }
        pxs(x, 6, nb, c);
        if (ps.loop_n[t]) gfx_fill(x + 6, 17, 2, 1, c);
    }
    /* the frame, its corners cut like the reference's */
    gfx_fill(FX0 + 2, FY0, FX1 - FX0 - 4, 1, P_FRAME); gfx_fill(FX0 + 2, FY1, FX1 - FX0 - 4, 1, P_FRAME);
    gfx_fill(FX0, FY0 + 2, 1, FY1 - FY0 - 4, P_FRAME); gfx_fill(FX1, FY0 + 2, 1, FY1 - FY0 - 4, P_FRAME);
    gfx_fill(FX0 + 1, FY0 + 1, 1, 1, P_FRAME); gfx_fill(FX1 - 1, FY0 + 1, 1, 1, P_FRAME);
    gfx_fill(FX0 + 1, FY1 - 1, 1, 1, P_FRAME); gfx_fill(FX1 - 1, FY1 - 1, 1, 1, P_FRAME);
    /* the scene's name, at the top of the frame */
    {
        const char *nm = ui.cur < PS_NFACTORY ? SCENE_UA[ui.cur] : sc.name;
        char pn[40];
        if (ui.page == PG_PATTERN) {                                /* the pattern's name: its scene, its track */
            q = put_s(pn, SCENE_UA[ui.pat[ui.trk] / PS_TRACKS]); q = put_s(q, " "); put_u(q, ui.pat[ui.trk] % PS_TRACKS + 1u);
            nm = pn;
        }
        int32_t w2 = pxf_w(nm, 1) * 2;
        uint16_t tc = ui.page == PG_PATTERN ? T_C[ui.trk] : ui.edited ? C_ACC : P_WHITE;
        if (w2 > FX1 - FX0 - 8) pxf((240 - pxf_w(nm, 1)) / 2, FY0 + 6, nm, 1, tc);
        else pxf((240 - w2) / 2, FY0 + 6, nm, 2, tc);
    }
    draw_menu(ui.grp, now - ui.grp_ms, now, T_C, L_C);
    /* PLAY: a shockwave from you on every beat; REC: the frame's corner beats red */
    if (ps.playing) {
        uint32_t bt = ps.tick % TPB;
        if (bt < TPB / 3u) { int32_t r = (int32_t)bt * 3; dot_ellipse(CX, CY, 12 + r, 5 + r * 2 / 5, 40, 0, ps.tick % (4u * TPB) < TPB ? P_WHITE : P_CYAN, 12u - bt * 12u / (TPB / 3u)); }
    }
    if (ui.play_ms && now - ui.play_ms < 500u) {                    /* pressing PLAY: a flash out of the portal */
        uint32_t a2 = now - ui.play_ms;
        for (k = 0; k < 16u; k++) dot_line(CX, CY, CX + isin(k * 64u + 256u) * (int32_t)a2 / 4 / 32767, CY + isin(k * 64u) * (int32_t)a2 / 10 / 32767, ps.playing ? P_WHITE : P_DIM, 12u - a2 / 50u, 3);
    }
    if (ps.rec && (now / 400u) & 1u) { gfx_fill(FX0 + 6, FY0 + 6, 6, 6, C_RED); }
    if (ui.rec_ms && now - ui.rec_ms < 600u) {                       /* pressing REC: a red ring closing in */
        int32_t r = 100 - (int32_t)(now - ui.rec_ms) / 6;
        dot_ellipse(CX, CY, r, r * 2 / 5, 56, now, C_RED, 14);
    }
    /* the ground: the distance rings flattened, you as a portal of dots */
    dot_ellipse(CX, CY, rad_px(512), rad_px(512) * 2 / 5, 24, 0, P_RING, 15);
    dot_ellipse(CX, CY, rad_px(2048), rad_px(2048) * 2 / 5, 48, 0, P_RING, 12);
    dot_ellipse(CX, CY, rad_px(6400), rad_px(6400) * 2 / 5, 72, 0, P_RING, 9);
    dot_ellipse(CX, CY, 11, 4, 20, now / 8u, P_CYAN, 14);
    dot_ellipse(CX, CY, 7, 2, 12, 1023u - now / 6u, P_WHITE, 12);
    for (k = 0; k < 3u; k++) {                                     /* motes rising from the portal */
        uint32_t ph = (now / 30u + k * 37u) % 40u;
        glow_px(CX - 6 + (int32_t)k * 6, CY - (int32_t)ph / 2, P_CYAN, 12 - ph / 4u);
    }
    /* the sounds: where they stand, a splash where each begins, sparks behind it */
    for (k = 0; k < PS_VOICES; k++) {
        const voice_t *w = &ps.v[k];
        if (!w->on) { v_was[k] = 0; continue; }
        ground(w, &gxs[k], &gys[k], &hs[k]);
        if (!v_was[k]) {
            uint32_t j = spl_i++ % NSPL, n;
            if (w->track == ui.trk) { arp_hist[arp_hn & 7u] = (int8_t)(w->note & 127); arp_hn++; }
            spl[j].x = (int16_t)gxs[k]; spl[j].y = (int16_t)gys[k]; spl[j].r = 2; spl[j].life = 14; spl[j].c = T_C[w->track];
            for (n = 0; n < 8u; n++) spark(gxs[k], gys[k] - hs[k], (int32_t)(rnd() % 33u) - 16, -(int32_t)(rnd() % 24u) - 4, 10u + rnd() % 8u, lighter(T_C[w->track]));
            v_was[k] = 1;
        }
        if (w->env > 4000 && (rnd() & 1u))
            spark(gxs[k], gys[k] - hs[k], (int32_t)(rnd() % 9u) - 4, (int32_t)(rnd() % 6u) + 2, 8u + rnd() % 14u, lighter(T_C[w->track]));
    }
    for (k = 0; k < NSPL; k++) if (spl[k].life) {
        dot_ellipse(spl[k].x, spl[k].y, spl[k].r, spl[k].r / 3 + 1, 16, 0, spl[k].c, spl[k].life);
        spl[k].r = (uint8_t)(spl[k].r + 2u); spl[k].life--;
    }
    for (k = 0; k < NSPK; k++) if (spk[k].life) {
        glow_px(spk[k].x / 16, spk[k].y / 16, spk[k].c, 3u + 12u * spk[k].life / spk[k].max);
        spk[k].x = (int16_t)(spk[k].x + spk[k].vx); spk[k].y = (int16_t)(spk[k].y + spk[k].vy);
        spk[k].vy = (int16_t)(spk[k].vy + 1); spk[k].life--;
    }
    /* the constellation: one track's sounding notes joined, in order of pitch */
    for (t = 0; t < PS_TRACKS; t++) {
        int32_t last = -1, lastn = -1;
        uint32_t n;
        for (n = 0; n < PS_VOICES; n++) {
            uint32_t m, best = PS_VOICES;
            for (m = 0; m < PS_VOICES; m++)
                if (ps.v[m].on && ps.v[m].track == t && (int32_t)ps.v[m].note > lastn && (best == PS_VOICES || ps.v[m].note < ps.v[best].note)) best = m;
            if (best == PS_VOICES) break;
            if (last >= 0) dot_line(gxs[last], gys[last] - hs[last], gxs[best], gys[best] - hs[best], T_C[t], 9, 2);
            last = (int32_t)best; lastn = ps.v[best].note;
        }
    }
    /* the stars themselves, their drops to the ground, the LFO rings on what an LFO moves */
    for (k = 0; k < PS_VOICES; k++) {
        const voice_t *w = &ps.v[k];
        uint32_t l;
        int32_t sx, sy, ring = 5;
        if (!w->on) continue;
        sx = gxs[k]; sy = gys[k] - hs[k];
        dot_line(sx, sy + 3, gxs[k], gys[k], T_C[w->track], 7, 3);
        dot_ellipse(gxs[k], gys[k], 3, 1, 8, 0, T_C[w->track], 10);
        for (l = 0; l < PS_LFOS; l++) {
            int32_t a = lfo_drive(l, w->track, MD_COUNT);
            if (!a) continue;
            dot_ellipse(sx, sy, ring + (ps.lfo_v[l] > 0 ? ps.lfo_v[l] * 3 / 32768 : 0), ring + (ps.lfo_v[l] > 0 ? ps.lfo_v[l] * 3 / 32768 : 0), 12, now / 4u + l * 80u, L_C[l], 11);
            ring += 3;
        }
        star(sx, sy, T_C[w->track], w->env > 30000, ((now / 90u + k * 7u) % 5u == 0u) ? 2u : (w->env >> 15));
    }
    /* the LFOs: three living waves at the frame's foot */
    lfo_hi = (uint8_t)((lfo_hi + 1u) & 31u);
    for (k = 0; k < PS_LFOS; k++) {
        uint32_t s2;
        int32_t x0 = FX0 + 8 + (int32_t)k * 76;
        lfo_hist[k][lfo_hi] = (uint16_t)(ps.lfo_v[k] + 32768);
        pxs(x0, FY1 - 14, k == 0 ? "L1" : k == 1 ? "L2" : "L3", lfo_drive(k, ui.trk, MD_COUNT) || lfo_drive(k, 0, MD_COUNT) ? L_C[k] : P_RING);
        for (s2 = 0; s2 < 32u; s2++) {
            int32_t v = (int32_t)lfo_hist[k][(lfo_hi + 1u + s2) & 31u] - 32768;
            glow_px(x0 + 18 + (int32_t)s2 * 3 / 2, FY1 - 9 - v * 6 / 32768, L_C[k], 4u + s2 / 3u);
        }
    }
    /* the four knobs: name and value, always, on every page; a bar for each LFO or knob that moves it */
    q = put_s(b, PG_NAME[ui.page]);
    if (ui.page >= PG_SOUND && ui.page <= PG_ARP) { q = put_s(q, " T"); put_u(q, ui.trk + 1u); }
    if (ui.page == PG_MATRIX || ui.page == PG_MATRIX2) { q = put_s(q, " "); put_u(q, ui.slot + 1u); }
    pxs(6, 191, b, ui.page >= PG_SOUND && ui.page <= PG_ARP ? T_C[ui.trk] : ui.page >= PG_LFO1 && ui.page <= PG_LFO3 ? L_C[ui.page - PG_LFO1] : P_FRAME);
    for (k = 0; k < 4u; k++) {
        char v[16];
        int32_t x = 4 + (int32_t)k * 59;
        pv_t r = pv(ui.page, k);
        uint32_t hot = ui.enc_ms[EN_K1 + k] && now - ui.enc_ms[EN_K1 + k] < 1200u;
        if (ui.page == PG_SCENE) {                              /* a macro knob: named by what it moves, each in turn */
            static const char *const MD_SHORT[MD_COUNT] = {"CUTOFF", "MORPH", "PITCH", "LEVEL", "DIST", "SPEED", "SIDE", "ROOM", "DETUNE", "TONE"};
            uint32_t i2, n2 = 0, pick, m = 0;
            for (i2 = 0; i2 < PS_SLOTS; i2++) if (sc.slot[i2].src == MS_M1 + k && sc.slot[i2].amt != 64 && sc.slot[i2].dst < MD_COUNT) n2++;
            pick = n2 ? (now / 1500u) % n2 : 0;
            for (i2 = 0; i2 < PS_SLOTS; i2++) if (sc.slot[i2].src == MS_M1 + k && sc.slot[i2].amt != 64 && sc.slot[i2].dst < MD_COUNT) {
                if (m++ == pick) { q = put_s(v, MD_SHORT[sc.slot[i2].dst]); if (n2 > 1u) put_s(q, "+"); }
            }
            pxs_fit(x + 2, 205, n2 ? v : r.name, 50, hot ? P_WHITE : RGB(0xC8, 0xD0, 0xE8));
        } else pxs_fit(x + 2, 205, r.name, 50, hot ? P_WHITE : P_DIM);
        pv_text(ui.page, k, v);
        if (pxf_w(v, 2) <= 52) pxf(x + 2, 220, v, 2, hot ? P_CYAN : P_WHITE);
        else pxs_fit(x + 2, 222, v, 52, hot ? P_CYAN : P_WHITE);
        if (r.md < MD_COUNT) {
            uint32_t l, n = 0;
            for (l = 0; l < 7u && n < 2u; l++) {
                int32_t a = lfo_drive(l, ui.trk, r.md);
                int32_t live, wbar;
                if (!a) continue;
                live = l < 3u ? ps.lfo_v[l] * a / 64 : (int32_t)sc.macro[l - 3u] * 258 * a / 64;
                wbar = ps_clamp((live < 0 ? -live : live) * 54 / 32768, 1, 54);
                gfx_fill(x + 2, 237 - (int32_t)n * 2, wbar, 1, l < 3u ? L_C[l] : P_WHITE);
                n++;
            }
        }
        if (ui.page == PG_SCENE) gfx_fill(x + 2, 237, (int32_t)sc.macro[k] * 54 / 127, 1, P_WHITE);
    }
    if (ui.msg_ms && (int32_t)(ui.msg_ms - now) > 0) {
        int32_t w2 = pxf_w(ui.msg, 2);
        gfx_fill(20, 86, 200, 34, P_BG);
        gfx_fill(20, 86, 200, 1, P_FRAME); gfx_fill(20, 119, 200, 1, P_FRAME);
        if (w2 > 196) pxs((240 - pxs_w(ui.msg)) / 2, 98, ui.msg, P_WHITE);
        else pxf((240 - w2) / 2, 96, ui.msg, 2, P_WHITE);
        ui.full = 1;
    }
}
static void ui_frame(void)
{
    uint32_t bnd, y0 = 0, run = 0;
    ui_leds();
    draw();
    ui.frames++;
    for (bnd = 0; bnd < 15u; bnd++) {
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
    for (i = 0; i < 27u; i++) ui.key_note[i] = -1;
    ui.full = 1;
    ui.mtime = 48;
    scene_load(0);
}

/* the intro: the portal opens, stars fall into it like the reference's constellation */
static void vis_intro(uint32_t t, const char *build)
{
    uint32_t k;
    int32_t r = (int32_t)(t / 12u > 60u ? 60u : t / 12u);
    gfx_fill(0, 0, W, H, P_BG);
    for (k = 8; k < W; k += 16) gfx_fill((int32_t)k, 0, 1, H, P_GRID);
    for (k = 6; k < H; k += 16) gfx_fill(0, (int32_t)k, W, 1, P_GRID);
    dot_ellipse(120, 170, r, r / 3, 40, t / 4u, P_CYAN, 15);
    dot_ellipse(120, 170, r * 2 / 3, r / 5, 28, 1023u - t / 3u, P_WHITE, 12);
    for (k = 0; k < 7u; k++) {
        int32_t x = 50 + (int32_t)k * 23, y = (int32_t)((t / 4u + k * 41u) % 150u) + 10;
        int32_t j;
        for (j = 1; j < 8; j++) glow_px(x, y - j * 4, P_CYAN, (uint32_t)(12 - j));
        star(x, y, k & 1u ? RGB(0x5C, 0xC8, 0xFF) : RGB(0xFF, 0x5C, 0x8A), 1, (t / 60u + k) % 3u);
    }
    {
        int32_t w2 = pxf_w("ПРОСТІР", 3);
        pxf((240 - w2) / 2, 40, "ПРОСТІР", 3, P_WHITE);
        pxs((240 - pxs_w("ROCKET / FM-1")) / 2, 80, "ROCKET / FM-1", P_CYAN);
    }
    (void)build;
}

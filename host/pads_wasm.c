/* ROCKET PADS on the phone: the firmware's own engine (firmware/pads/pads_dsp.c) built for WebAssembly, so FM1 Pocket's
 * PADS tab plays without an FM-1 exactly as the FM-1 plays: the same voices, sequencer, 16 effects and LEAD. The phone
 * keeps its sounds as 16-bit (SF_PCM16): what the FM-1 has to squeeze, the phone need not.
 *   clang --target=wasm32 -O2 -nostdlib -Wl,--no-entry -Ibuild/gen host/pads_wasm.c -o pads.wasm */
#include <stdint.h>
#include <stddef.h>
#include "abyss_tables.h"
/* (no libc here: the compiler's own copies and fills land on these) */
void *memset(void *d, int c, size_t n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
static uint32_t out_q[64], out_w, out_r;
#define PD_OUT(pkt) (out_q[out_w++ & 63u] = (pkt))
#include "../firmware/pads/pads_dsp.c"

#define EXPORT(n) __attribute__((export_name(n)))
extern unsigned char __heap_base;
static uint32_t heap_top;

EXPORT("alloc") uint8_t *w_alloc(uint32_t n)       /* a sound's room (16-bit), the memory grown as it fills */
{
    uint32_t at, need, have;
    if (!heap_top) heap_top = ((uint32_t)&__heap_base + 15u) & ~15u;
    at = heap_top;
    heap_top = (heap_top + n + 15u) & ~15u;
    need = (heap_top + 65535u) / 65536u;
    have = (uint32_t)__builtin_wasm_memory_size(0);
    if (need > have && __builtin_wasm_memory_grow(0, need - have) == (uint32_t)-1) { heap_top = at; return 0; }
    return (uint8_t *)at;
}
EXPORT("free_all") void w_free_all(void) { heap_top = 0; }
EXPORT("init") void w_init(void)
{
    uint32_t k;
    dsp_init();
    pd_st.master = 30000;
    for (k = 0; k < PD_N; k++) { pd[k].vol = 85; pd[k].pan = 50; pd[k].end = 1000; pd[k].cut = 100; pd[k].rel = 20; }
    for (k = 0; k < PT_N; k++) pt[k].bars = 1;
    for (k = 0; k < FX_COUNT; k++) { sg.fxa[k] = 50; sg.fxb[k] = 50; }
    sg.bpm = 120; sg.quant = 1; sg.scale = 2; sg.root = 12;
}
EXPORT("set_sample") void w_set_sample(uint32_t p, const uint8_t *src, uint32_t n, uint32_t rate, uint32_t fmt)
{
    uint32_t k;
    if (p >= PD_N) return;
    for (k = 0; k < PD_VOICES; k++) if (vc[k].on && vc[k].pad == p) vc[k].on = 0;
    sm_src[p] = n ? src : 0; sm_len[p] = n; sm_rate[p] = (uint16_t)rate; sm_fmt[p] = (uint8_t)fmt;
}
/* a pad's settings: 0 vol 1 pitch 2 pan 3 filter 4 start 5 end 6 attack 7 release 8 mode 9 reverse 10 choke 11 fine */
EXPORT("pad_set") void w_pad_set(uint32_t p, uint32_t f, int32_t v)
{
    pad_t *q = &pd[p % PD_N];
    switch (f) {
    case 0: q->vol = (uint8_t)v; break; case 1: q->pitch = (int8_t)v; break; case 2: q->pan = (uint8_t)v; break;
    case 3: q->cut = (uint8_t)v; break; case 4: q->start = (uint16_t)v; break; case 5: q->end = (uint16_t)v; break;
    case 6: q->atk = (uint8_t)v; break; case 7: q->rel = (uint8_t)v; break; case 8: q->mode = (uint8_t)v; break;
    case 9: q->rev = (uint8_t)v; break; case 10: q->choke = (uint8_t)v; break; default: q->fine = (int8_t)v; break;
    }
}
EXPORT("pad_get") int32_t w_pad_get(uint32_t p, uint32_t f)
{
    const pad_t *q = &pd[p % PD_N];
    switch (f) {
    case 0: return q->vol; case 1: return q->pitch; case 2: return q->pan; case 3: return q->cut; case 4: return q->start;
    case 5: return q->end; case 6: return q->atk; case 7: return q->rel; case 8: return q->mode; case 9: return q->rev;
    case 10: return q->choke; default: return q->fine;
    }
}
/* the song: 0 bpm 1 swing 2 quant 3 metro 4 scale 5 root 6 chain 7 keys 8 DJ filter 9..16 LEAD (mode rate ring mix oct
 * tone gate chord) 20+i an effect's first value, 40+i its second, 60 the effects on (bits) */
EXPORT("song_set") void w_song_set(uint32_t f, int32_t v)
{
    if (f >= 20u && f < 36u) { sg.fxa[f - 20u] = (uint8_t)v; return; }
    if (f >= 40u && f < 56u) { sg.fxb[f - 40u] = (uint8_t)v; return; }
    switch (f) {
    case 0: sg.bpm = (uint8_t)pd_clamp(v, 60, 220); break; case 1: sg.swing = (uint8_t)v; break; case 2: sg.quant = (uint8_t)v; break;
    case 3: sg.metro = (uint8_t)v; break; case 4: sg.scale = (uint8_t)v; break; case 5: sg.root = (uint8_t)v; break;
    case 6: sg.chain = (uint8_t)v; break; case 7: sg.keys = (uint8_t)v; break; case 8: sg.master_cut = (uint8_t)v; break;
    case 9: sg.lmode = (uint8_t)v; break; case 10: sg.lrate = (uint8_t)v; break; case 11: sg.lring = (uint8_t)v; break;
    case 12: sg.lmix = (uint8_t)v; break; case 13: sg.loct = (uint8_t)v; break; case 14: sg.ltone = (uint8_t)v; break;
    case 15: sg.lgate = (uint8_t)v; break; case 16: sg.lchord = (uint8_t)v; break; case 60: sg.fxon = (uint16_t)v; break;
    }
}
EXPORT("song_get") int32_t w_song_get(uint32_t f)
{
    if (f >= 20u && f < 36u) return sg.fxa[f - 20u];
    if (f >= 40u && f < 56u) return sg.fxb[f - 40u];
    switch (f) {
    case 0: return sg.bpm; case 1: return sg.swing; case 2: return sg.quant; case 3: return sg.metro; case 4: return sg.scale;
    case 5: return sg.root; case 6: return sg.chain; case 7: return sg.keys; case 8: return sg.master_cut; case 9: return sg.lmode;
    case 10: return sg.lrate; case 11: return sg.lring; case 12: return sg.lmix; case 13: return sg.loct; case 14: return sg.ltone;
    case 15: return sg.lgate; case 16: return sg.lchord; case 60: return sg.fxon; default: return 0;
    }
}
EXPORT("on") void w_on(uint32_t p, int32_t semis, uint32_t vel) { pad_on(p, semis, vel); }
EXPORT("off") void w_off(uint32_t p) { pad_off(p); }
EXPORT("lead_key") void w_lead_key(int32_t semis, uint32_t on) { lead_key(semis, on); }
EXPORT("all_off") void w_all_off(void) { voices_all_off(); }
EXPORT("play") void w_play(uint32_t on)
{
    if (on && !pd_st.playing) { pd_st.tick = 0; pd_st.tacc = 0; pd_st.ticks_all = 0; pd_st.pat = pd_st.pat_next; pd_st.playing = 1; }
    else if (!on && pd_st.playing) {
        uint32_t k;
        pd_st.playing = 0; pd_st.rec = 0;
        for (k = 0; k < PD_VOICES; k++) if (vc[k].on && vc[k].mode != M_ONESHOT && !vc[k].held) vc[k].rel = 1;
    }
}
EXPORT("rec") void w_rec(uint32_t on) { pd_st.rec = (uint8_t)on; if (on && !pd_st.playing) w_play(1); }
EXPORT("pattern") void w_pattern(uint32_t k) { pd_st.pat_next = (uint8_t)(k % PT_N); if (!pd_st.playing) pd_st.pat = pd_st.pat_next; }
/* 0 playing 1 rec 2 tick 3 pattern 4 next 5 the pattern's ticks */
EXPORT("state") uint32_t w_state(uint32_t f)
{
    switch (f) {
    case 0: return pd_st.playing; case 1: return pd_st.rec; case 2: return pd_st.tick; case 3: return pd_st.pat;
    case 4: return pd_st.pat_next; default: return pat_ticks(pd_st.pat);
    }
}
EXPORT("rec_add") int32_t w_rec_add(uint32_t pad, uint32_t vel)   /* (as the FM-1's REC: quantised, once) */
{
    static const uint8_t QT[5] = {0, 24, 48, 16, 12};
    pat_t *p = &pt[pd_st.pat];
    uint32_t t = pd_st.tick, q = QT[sg.quant % 5u], len = pat_ticks(pd_st.pat), i, skip = 0;
    if (p->n >= PT_EV) return -1;
    if (q) { uint32_t qt = (t + q / 2u) / q * q; skip = qt > t; t = qt % len; }
    for (i = 0; i < p->n; i++) if (p->e[i].tick == t && p->e[i].pad == pad) return (int32_t)i;
    p->e[p->n].tick = (uint16_t)t; p->e[p->n].len = TP16; p->e[p->n].pad = (uint8_t)pad; p->e[p->n].vel = (uint8_t)(skip ? vel | 0x80u : vel);
    return (int32_t)p->n++;
}
EXPORT("rec_len") void w_rec_len(uint32_t k, uint32_t i, uint32_t len) { if (i < pt[k % PT_N].n) pt[k % PT_N].e[i].len = (uint16_t)len; }
EXPORT("rec_erase") void w_rec_erase(uint32_t pad)
{
    pat_t *p = &pt[pd_st.pat];
    uint32_t i, j = 0;
    for (i = 0; i < p->n; i++) if (p->e[i].pad != pad) p->e[j++] = p->e[i];
    p->n = (uint8_t)j;
}
EXPORT("pat_ptr") ev_t *w_pat_ptr(uint32_t k) { return pt[k % PT_N].e; }   /* (6 bytes each: tick, len, pad, vel) */
EXPORT("pat_n") uint32_t w_pat_n(uint32_t k) { return pt[k % PT_N].n; }
EXPORT("pat_set_n") void w_pat_set_n(uint32_t k, uint32_t n) { pt[k % PT_N].n = (uint8_t)(n > PT_EV ? PT_EV : n); }
EXPORT("pat_bars") uint32_t w_pat_bars(uint32_t k, uint32_t b)
{
    if (b) pt[k % PT_N].bars = (uint8_t)(b == 2u || b == 4u ? b : 1u);
    return pt[k % PT_N].bars ? pt[k % PT_N].bars : 1u;
}
EXPORT("ticks_all") uint32_t w_ticks_all(void) { return pd_st.ticks_all; }
EXPORT("hits") uint32_t w_hits(uint32_t hi)       /* the pads hit since the last look (two halves of 64 bits) */
{
    uint32_t v = (uint32_t)(hi ? pd_st.hit64 >> 32 : pd_st.hit64);
    if (hi) pd_st.hit64 &= 0xFFFFFFFFull; else pd_st.hit64 &= ~0xFFFFFFFFull;
    return v;
}
EXPORT("master") void w_master(uint32_t q15) { pd_st.master = (int16_t)q15; }
EXPORT("rs_start") void w_rs_start(void) { rs_start(); }
EXPORT("rs_stop") uint32_t w_rs_stop(void) { rsm.on = 0; return rsm.nblk; }
EXPORT("rs_buf") uint8_t *w_rs_buf(void) { return rsm_buf; }
EXPORT("rs_on") uint32_t w_rs_on(void) { return rsm.on; }
static float fout[2 * 128];
EXPORT("render") float *w_render(uint32_t frames)   /* frames <= 128, a multiple of 32: L, R interleaved */
{
    static int32_t b[2 * AB_BLOCK];
    uint32_t f, i;
    for (f = 0; f < frames; f += AB_BLOCK) {
        dsp_render(b, AB_BLOCK);
        for (i = 0; i < 2u * AB_BLOCK; i++) fout[2u * f + i] = (float)b[i] * (1.0f / 32768.0f);
    }
    out_r = out_w;                                   /* (the MIDI the FM-1 would send: not needed here) */
    return fout;
}

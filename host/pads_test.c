/* ROCKET PADS host test: the built-in kit made and encoded as the FM-1 does it, every pad played, a pattern
 * sequenced, each mix effect on in turn, keys mode, resampling into a new pad: no overflow, sound where there
 * should be, the time a block takes. WAVs into build/pads/.
 *   cc -O2 -Ibuild/gen host/pads_test.c -o build/pads_test && build/pads_test build/pads */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include "abyss_tables.h"
#include "../firmware/pads/pads_dsp.c"

static uint8_t flash[300000];
static FILE *wf; static double ss; static long nn; static int32_t pk;
static void wav_open(const char *d, const char *n) { char p[256]; snprintf(p, sizeof p, "%s/%s.wav", d, n); wf = fopen(p, "wb"); fseek(wf, 44, SEEK_SET); ss = 0; nn = 0; pk = 0; }
static void wav_close(void)
{
    uint32_t n = (uint32_t)ftell(wf) - 44u, fs = AB_FS; uint8_t h[44];
    memcpy(h, "RIFF", 4); *(uint32_t *)(h + 4) = 36 + n; memcpy(h + 8, "WAVEfmt ", 8); *(uint32_t *)(h + 16) = 16;
    *(uint16_t *)(h + 20) = 1; *(uint16_t *)(h + 22) = 2; *(uint32_t *)(h + 24) = fs; *(uint32_t *)(h + 28) = fs * 4;
    *(uint16_t *)(h + 32) = 4; *(uint16_t *)(h + 34) = 16; memcpy(h + 36, "data", 4); *(uint32_t *)(h + 40) = n;
    fseek(wf, 0, SEEK_SET); fwrite(h, 1, 44, wf); fclose(wf);
}
static double us_max;
static void run(double sec)
{
    int32_t buf[2 * AB_BLOCK]; long b, blocks = (long)(sec * AB_FS / AB_BLOCK);
    for (b = 0; b < blocks; b++) {
        clock_t t0 = clock(); uint32_t i; double us;
        dsp_render(buf, AB_BLOCK);
        us = (double)(clock() - t0) / CLOCKS_PER_SEC * 1e6; if (us > us_max) us_max = us;
        for (i = 0; i < 2 * AB_BLOCK; i++) {
            int32_t v = buf[i]; int16_t s;
            if (v > 32767 || v < -32768) { fprintf(stderr, "overflow %d\n", v); exit(1); }
            s = (int16_t)v; fwrite(&s, 2, 1, wf); ss += (double)v * v; nn++; if (abs(v) > pk) pk = abs(v);
        }
    }
}
static double rms(void) { return nn ? __builtin_sqrt(ss / nn) : 0; }
static int fails;
static void check(const char *what, double lo)
{
    double r = rms(); int bad = r < lo || pk > 32767;
    printf("%s %-22s peak %6d rms %7.0f\n", bad ? "FAIL" : "ok  ", what, pk, r);
    fails += bad;
}
int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    static int16_t pcm[16000 * 2];
    uint32_t off = 0, k, i;
    dsp_init();
    pd_st.master = 30000;
    for (k = 0; k < 16; k++) {                      /* the kit, as the first start makes it */
        uint32_t n = kit_make(k, pcm, sizeof pcm / 2), nb = (n + SM_BLK - 1) / SM_BLK;
        ima_t st = {0, 0};
        for (i = n; i < nb * SM_BLK; i++) pcm[i] = 0;
        for (i = 0; i < nb; i++) adpcm_enc_block(&st, pcm + i * SM_BLK, flash + off + i * SM_BLKB);
        sm_src[k] = flash + off; sm_len[k] = n; sm_rate[k] = 16000;
        off += nb * SM_BLKB;
        pd[k] = (pad_t){0, 0, 90, 50, 0, 1000, 0, 30, M_ONESHOT, 0, 0, 100, {0, 0}};
    }
    printf("kit: %u bytes\n", off);
    wav_open(dir, "pads");
    for (k = 0; k < 16; k++) { pad_on(k, 0, 110); run(0.45); }
    check("16 pads", 800);
    wav_close();

    /* a pattern: kick on the beat, hats on the 8ths, snare on 2 and 4, bass on the 16ths, at 190 BPM */
    sg.bpm = 190; sg.swing = 30;
    pt[0].bars = 1; pt[0].n = 0;
    for (i = 0; i < 16; i++) {
        uint32_t t = i * TP16;
        if (i % 4 == 0) pt[0].e[pt[0].n++] = (ev_t){(uint16_t)t, 0, 0, 120};
        if (i % 2 == 1) pt[0].e[pt[0].n++] = (ev_t){(uint16_t)t, 0, 3, 90};
        if (i == 4 || i == 12) pt[0].e[pt[0].n++] = (ev_t){(uint16_t)t, 0, 1, 110};
        if (i % 4 != 0) pt[0].e[pt[0].n++] = (ev_t){(uint16_t)t, 12, 11, 100};
    }
    pd[11].mode = M_GATE;
    pd_st.playing = 1; pd_st.tick = 0;
    wav_open(dir, "pattern"); run(4.0); check("pattern 190 BPM", 2000); wav_close();

    for (k = 0; k < FX_COUNT; k++) {               /* each effect on the pattern */
        char nm[40];
        memset(&sg.fxa, 50, sizeof sg.fxa); memset(&sg.fxb, 70, sizeof sg.fxb);
        sg.fxon = (uint16_t)(1u << k);
        snprintf(nm, sizeof nm, "fx_%02u", k);
        wav_open(dir, nm); run(2.0);
        snprintf(nm, sizeof nm, "FX %s", FX_NAME[k]); check(nm, 500); wav_close();
    }
    sg.fxon = 0xFFFF;                               /* all at once */
    wav_open(dir, "fx_all"); run(2.0); check("FX all 16", 100); wav_close();
    sg.fxon = 0;

    /* resampling two bars into pad 16, then played back at +7 semitones in keys mode */
    rs_start(); wav_open(dir, "resample_src"); run(2.6); wav_close(); rsm.on = 0;
    pd_st.playing = 0; voices_all_off();
    sm_src[16] = rsm_buf; sm_len[16] = rsm.nblk * SM_BLK; sm_rate[16] = 16000;
    pd[16] = (pad_t){0, 0, 100, 50, 0, 1000, 0, 20, M_ONESHOT, 0, 0, 100, {0, 0}};
    printf("resampled: %u blocks (%.2f s)\n", rsm.nblk, rsm.nblk * 256 / 16000.0);
    wav_open(dir, "resample_play"); run(0.1); pad_on(16, 7, 120); run(2.0); check("resample +7", 1000); wav_close();

    /* the bell in keys mode: a chord, a loop pad reversed */
    pd[14].mode = M_LOOP; pd[14].rev = 1; pd[14].start = 100; pd[14].end = 600;
    wav_open(dir, "keys"); pad_on(14, 0, 100); pad_on(14, 4, 100); pad_on(14, 7, 100); run(1.0); pad_off(14); run(1.0);
    check("keys chord, loop rev", 500); wav_close();
    /* LEAD: the drums singing an arp (UP over a minor 7th, 1/16), then a held chord (DRONE) */
    pd_st.playing = 1; pd_st.tick = 0; sg.bpm = 140; sg.scale = 2; sg.root = 12 + 9;   /* A minor */
    sg.lmode = L_UP; sg.lchord = 1; sg.lrate = 2; sg.lring = 85; sg.lmix = 80; sg.ltone = 60; sg.lgate = 70; sg.loct = 2;
    wav_open(dir, "lead_arp"); run(4.0); check("LEAD arp on the drums", 1500); wav_close();
    sg.lmode = L_DRONE;
    wav_open(dir, "lead_drone"); run(3.0); check("LEAD drone", 1500); wav_close();
    sg.lmode = L_OFF;
    /* the same kit as 8-bit mu-law at 24 kHz (the FM-1's clean form) */
    {
        static uint8_t ul[16][24000];
        for (k = 0; k < 16; k++) {
            uint32_t n = kit_make(k, pcm, sizeof pcm / 2), j;     /* (16 kHz sounds, stored at 16 kHz in mu-law) */
            for (j = 0; j < n && j < 24000; j++) ul[k][j] = ulaw_enc(pcm[j]);
            sm_src[k] = ul[k]; sm_len[k] = n; sm_rate[k] = 16000; sm_fmt[k] = SF_ULAW;
        }
        wav_open(dir, "pattern_ulaw"); run(3.0); check("pattern, mu-law kit", 2000); wav_close();
    }
    {                                               /* the average cost: the pattern with every effect on */
        int32_t buf[2 * AB_BLOCK]; long b; clock_t t0;
        sg.fxon = 0xFFFF; pd_st.playing = 1; sg.lmode = L_UP;
        t0 = clock();
        for (b = 0; b < 20000; b++) dsp_render(buf, AB_BLOCK);
        printf("average block, all effects, pattern: %.2f us\n", (double)(clock() - t0) / CLOCKS_PER_SEC * 1e6 / 20000);
        sg.fxon = 0;
        t0 = clock();
        for (b = 0; b < 20000; b++) { if (b % 200 == 0) for (k = 0; k < 12; k++) pad_on(k, 0, 100); dsp_render(buf, AB_BLOCK); }
        printf("average block, 12 voices, no effects: %.2f us\n", (double)(clock() - t0) / CLOCKS_PER_SEC * 1e6 / 20000);
    }
    printf("slowest block %.1f us of %.0f\n%d failed\n", us_max, 1e6 * AB_BLOCK / AB_FS, fails);
    return fails != 0;
}

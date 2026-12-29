/* ROCKET PROSTIR on the computer: every factory scene played (a chord held, then notes), rendered to WAV, with the
 * level, the stereo width, the time a block takes.
 *   cc -O2 -Ibuild/gen -Ifirmware/dsp host/ps_test.c -o build/ps_test -lm && build/ps_test build/ps */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "abyss_tables.h"
#include "../firmware/prostir/ps_dsp.c"
#include "../firmware/prostir/ps_presets.h"

static void wav(const char *fn, const int16_t *x, uint32_t frames)
{
    FILE *f = fopen(fn, "wb"); uint32_t sr = AB_FS, b = frames * 4, v; uint16_t s;
    fwrite("RIFF", 1, 4, f); v = 36 + b; fwrite(&v, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    v = 16; fwrite(&v, 4, 1, f); s = 1; fwrite(&s, 2, 1, f); s = 2; fwrite(&s, 2, 1, f); fwrite(&sr, 4, 1, f);
    v = sr * 4; fwrite(&v, 4, 1, f); s = 4; fwrite(&s, 2, 1, f); s = 16; fwrite(&s, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&b, 4, 1, f); fwrite(x, 2, frames * 2, f); fclose(f);
}
int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    uint32_t s, fails = 0;
    int only = argc > 2 ? atoi(argv[2]) : -1, mute = argc > 3 ? atoi(argv[3]) : 0;
    dsp_init();
    for (s = 0; s < PS_NFACTORY; s++) {
        if (only >= 0 && (int)s != only) continue;
        uint32_t secs = 9, frames = AB_FS * secs, b, nb = frames / AB_BLOCK, i;
        int16_t *o = malloc(frames * 4);
        int32_t blk[2 * AB_BLOCK];
        double sl = 0, sr = 0, slr = 0, pk = 0, worst = 0, tsum = 0;
        char fn[256];
        sc = PS_FACTORY[s]; { uint32_t f; for (f = 0; f < 8u; f++) sc.fx[f] = PS_FACTORY_FX[s][f]; }
        ps_reset_voices();
        ps.mute = (uint8_t)mute;
        ps.loop_n[0] = ps.loop_n[1] = ps.loop_n[2] = 0;
        for (b = 0; b < nb; b++) {
            double t = (double)b * AB_BLOCK / AB_FS;
            struct timespec a, z;
            /* the score: a chord 0.2..4 s; then single notes */
            if (b == (uint32_t)(0.2 * AB_FS / AB_BLOCK)) { ps_key(ps_degree_note(0), 100, 1); ps_key(ps_degree_note(2), 100, 1); }
            if (b == (uint32_t)(4.0 * AB_FS / AB_BLOCK)) { ps_key(ps_degree_note(0), 0, 0); ps_key(ps_degree_note(2), 0, 0); }
            if (t > 4.5 && t < 8.0) {
                static const int8_t MEL[8] = {0, 2, 4, 3, 5, 4, 2, 1};
                uint32_t k = (uint32_t)((t - 4.5) / 0.4375), ko = (uint32_t)((t - 4.5 - (double)AB_BLOCK / AB_FS) / 0.4375);
                if (t - (double)AB_BLOCK / AB_FS <= 4.5 || k != ko) {
                    if (t - (double)AB_BLOCK / AB_FS > 4.5) ps_key(ps_degree_note(MEL[ko & 7]), 0, 0);
                    if (k < 8) ps_key(ps_degree_note(MEL[k & 7]), 110, 1);
                }
            }
            clock_gettime(CLOCK_MONOTONIC, &a);
            dsp_render(blk, AB_BLOCK);
            clock_gettime(CLOCK_MONOTONIC, &z);
            {
                double us = (z.tv_sec - a.tv_sec) * 1e6 + (z.tv_nsec - a.tv_nsec) / 1e3;
                tsum += us; if (us > worst) worst = us;
            }
            for (i = 0; i < AB_BLOCK; i++) {
                double l = blk[2 * i], r = blk[2 * i + 1];
                o[2 * (b * AB_BLOCK + i)] = (int16_t)blk[2 * i];
                o[2 * (b * AB_BLOCK + i) + 1] = (int16_t)blk[2 * i + 1];
                sl += l * l; sr += r * r; slr += l * r;
                if (fabs(l) > pk) pk = fabs(l);
                if (fabs(r) > pk) pk = fabs(r);
            }
        }
        {
            double rms = sqrt((sl + sr) / (2.0 * nb * AB_BLOCK)) / 32768, corr = slr / sqrt(sl * sr + 1);
            int bad = rms < 0.01 || pk >= 32767;
            fails += bad;
            printf("%-12s rms %.3f peak %.2f corr %.2f  block %.1f us (worst %.1f)%s\n", sc.name, rms, pk / 32768, corr,
                   tsum / nb, worst, bad ? "  <- check" : "");
        }
        snprintf(fn, sizeof fn, "%s/%02u_%s.wav", dir, s + 1, sc.name);
        for (i = 0; fn[i]; i++) if (fn[i] == ' ') fn[i] = '_';
        wav(fn, o, frames);
        free(o);
    }
    printf("%u scenes, %u to check\n", (unsigned)PS_NFACTORY, fails);
    return fails != 0;
}

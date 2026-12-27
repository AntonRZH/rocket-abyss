/* ROCKET PETRI host test: every culture at the corners of GROW, FORM, MUTATE, high and low notes, CRISIS: no
 * overflow, no silence where a held note should sound, and the time a block takes.
 *   cc -O2 -DROCKET_PETRI -Ibuild/gen -Ifirmware/dsp host/cult_test.c -o build/cult_test && build/cult_test */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include "abyss_tables.h"
#include "../firmware/dsp/abyss_dsp.c"
#include "../firmware/dsp/abyss_presets.h"
int main(void)
{
    static const int C[4][3] = {{0, 0, 0}, {100, 100, 100}, {50, 0, 100}, {0, 100, 50}};
    int fails = 0, c, k, nt, cr;
    for (cr = 0; cr < 2; cr++)
    for (c = 1; c <= 10; c++)
        for (k = 0; k < 4; k++)
            for (nt = 0; nt < 3; nt++) {
                int32_t buf[2 * AB_BLOCK], pk = 0; double ss = 0; long b, i;
                int note = nt == 0 ? 24 : nt == 1 ? 57 : 96;
                clock_t t0;
                dsp_init();
                for (i = 0; i < P_COUNT; i++) ab.p[i] = AB_P[i].def;
                ab.master = 32767; ab.p[P_SUS] = 100; ab.p[P_CUTOFF] = 127; ab.p[P_VOICES] = 4;
                ab.p[P_CULT] = (int16_t)c; ab.p[P_GROW] = (int16_t)C[k][0]; ab.p[P_FORM] = (int16_t)C[k][1]; ab.p[P_MUTATE] = (int16_t)C[k][2];
                if (cr) { ab.p[P_CULT2] = (int16_t)(11 - c); ab.p[P_CROSS] = 80; }
                for (i = 0; i < 4; i++) { ab.vnote[i] = (uint8_t)(note + 4 * i); ab.vgate[i] = 1; ab.vtrig[i]++; ab.vvel[i] = 100; }
                ab.vused = 15; ab.note = (uint8_t)note;
                t0 = clock();
                for (b = 0; b < (long)(2.0 * AB_FS / AB_BLOCK); b++) {
                    dsp_render(buf, AB_BLOCK);
                    for (i = 0; i < 2 * AB_BLOCK; i++) { int32_t v = buf[i]; if (abs(v) > pk) pk = abs(v); if (b > 1000) ss += (double)v * v; }
                }
                {
                    double us = (double)(clock() - t0) / CLOCKS_PER_SEC * 1e6 / (2.0 * AB_FS / AB_BLOCK);
                    double rms = __builtin_sqrt(ss / ((2.0 * AB_FS / AB_BLOCK - 1001) * 2 * AB_BLOCK));
                    int bad = pk > 32767 || (rms < 30 && c != 9 && !(cr && c == 2 && !C[k][2]));
                    if (bad || nt == 1) printf("%s cult %2d%s g%3d f%3d m%3d note %2d  peak %6d rms %7.0f  %5.1f us/block\n", bad ? "FAIL" : "ok  ", c,
                                   cr ? "+X" : "  ", C[k][0], C[k][1], C[k][2], note, pk, rms, us);
                    fails += bad;
                }
            }
    printf("%d failed\n", fails);
    return fails != 0;
}

/* ROCKET PROSTIR's screen on the computer: the engine and the face with the hardware stubbed; frames to PPM.
 *   cc -O2 -Ibuild/gen -Ifirmware/dsp -Ifirmware/src host/ps_screen.c -o build/ps_screen -lm && build/ps_screen build/ps */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#define section(x) unused
#include "abyss_tables.h"
#include "abyss_fonts.h"
static uint32_t fm1_ms;
static void fm1_lcd_wait(void) {} static void fm1_lcd_deselect(void) {}
static void fm1_lcd_send_cmd(uint8_t c) { (void)c; } static void fm1_lcd_send_data(const void *p, uint32_t n) { (void)p; (void)n; }
static struct { uint32_t notes, buttons; } fm1_in;
#define FM1_NENC 7u
#define FM1_NCOL 8u
static const int8_t FM1_KEYMAP[5][8];
static uint8_t fm1_led[8], fm1_led_dim[8], fm1_led_mid[8], fm1_led_breath[8];
static uint32_t ed_press, ed_rel;
static uint32_t fm1_input_edges(uint32_t *rel) { uint32_t p = ed_press; *rel = ed_rel; ed_press = ed_rel = 0; return p; }
static int32_t enc_q[7];
static int32_t fm1_enc_take(uint32_t i) { int32_t v = enc_q[i]; enc_q[i] = 0; return v; }
#define MQ 64u
static uint32_t midi_in_q[MQ], midi_in_ms[MQ], mi_r, mi_w; static uint8_t midi_in_overflow;
#include "../firmware/prostir/ps_dsp.c"
#include "../firmware/prostir/ps_ui.c"
static int scene_save(void) { return 0; }
static void ppm(const char *fn)
{
    FILE *f = fopen(fn, "wb"); uint32_t i;
    fprintf(f, "P6 240 240 255\n");
    for (i = 0; i < 240u * 240u; i++) { uint16_t v = (uint16_t)((fb[i] >> 8) | (fb[i] << 8)); uint8_t c[3] = {(uint8_t)((v >> 11) << 3), (uint8_t)(((v >> 5) & 63) << 2), (uint8_t)((v & 31) << 3)}; fwrite(c, 1, 3, f); }
    fclose(f);
}
static void run_ms(uint32_t ms)
{
    int32_t blk[2 * AB_BLOCK]; uint32_t b, nb = ms * AB_FS / 1000u / AB_BLOCK;
    for (b = 0; b < nb; b++) { dsp_render(blk, AB_BLOCK); if (b % 44u == 0u) fm1_ms++; }
    fm1_ms += ms - nb / 44u;
}
int main(int argc, char **argv)
{
    char fn[256]; const char *d = argc > 1 ? argv[1] : ".";
    uint32_t s, k;
    dsp_init(); ui_init(); ui.live = 1;
    if (argc > 2) {                      /* an animation: scene, frames at 25 fps, a chord then a melody */
        static const uint8_t MEL[8] = {0, 2, 4, 7, 4, 9, 7, 2};
        uint32_t f, sci = (uint32_t)atoi(argv[2]);
        scene_load(sci); ui.page = PG_SCENE;
        static const uint8_t TOUR[10] = {PG_SCENE, PG_MUSIC, PG_SOUND, PG_SHAPE, PG_MOVE, PG_ARP, PG_FX, PG_SPACE, PG_LFO1, PG_PATTERN};
        for (f = 0; f < 300u; f++) {
            if (argc > 3) { ui.page = TOUR[(f / 30u) % 10u]; if (f % 30u == 15u && ui.page == PG_PATTERN) pv_turn(PG_PATTERN, 0, 3); if (f == 0u) ps.playing = 1; }
            uint32_t m = f / 12u;
            if (f < 60u) fm1_in.notes = (1u << 0) | (1u << 4);
            else fm1_in.notes = f % 12u < 9u ? 1u << MEL[m % 8u] : 0;
            ui_poll(); run_ms(40); draw();
            snprintf(fn, sizeof fn, "%s/a%03u.ppm", d, f); ppm(fn);
        }
        return 0;
    }
    for (k = 0; k < 4u; k++) { vis_intro(k * 500u, "x"); snprintf(fn, sizeof fn, "%s/intro%u.ppm", d, k); ppm(fn); }
    {   /* every menu once: scene, page, track; the keys held a while, the menu opened 300 ms before the shot */
        static const uint8_t SCN[10] = {0, 0, 1, 3, 4, 8, 10, 1, 5, 2};
        static const uint8_t PG[10] = {PG_SCENE, PG_MUSIC, PG_MOVE, PG_FX, PG_SOUND, PG_SPACE, PG_LFO1, PG_MATRIX, PG_PATTERN, PG_REC};
        for (s = 0; s < 10u; s++) {
            scene_load(SCN[s]); ui.trk = s % 3u; ui.page = PG[s];
            if (PG[s] == PG_REC) { ps.playing = 1; ps.rec = 1; }
            fm1_in.notes = (1u << 0) | (1u << 4); ui_poll();
            for (k = 0; k < 40u; k++) {
                if (PG[s] == PG_PATTERN && k == 20u) pv_turn(PG_PATTERN, 0, 4);
                run_ms(33); ui_poll(); draw();
            }
            snprintf(fn, sizeof fn, "%s/screen%u.ppm", d, s); ppm(fn);
            fm1_in.notes = 0; ui_poll(); run_ms(300); ps.playing = 0; ps.rec = 0;
        }
    }
    return 0;
}

/* ROCKET PROSTIR: the factory scenes. Each: three tracks (an instrument and its path through space), the room, three
 * LFOs and the matrix (the knobs on SCENE: KNOB 1..4 = macros, each on several targets with their ranges).
 * inst_t order: role src table morph | tone ratio unison detune | cut res fenv oct | atk dec sus rel |
 *               path speed dist spread | height chaos level room | glide rate live gate | chord on */
#define I(...) {__VA_ARGS__, {0, 0}}
#define OFF I(0, 0, 0, 0,  0, 0, 1, 0,  64, 0, 0, 2,  20, 60, 90, 60,  0, 40, 30, 40,  64, 0, 0, 40,  0, 2, 0, 60,  0, 0)
#define L(sh, rate, sync) {sh, rate, sync, 0}
#define S(src, dst, amt, tr) {src, dst, amt, tr}
#define S0 {0, 0, 64, 0}

static const scene_t PS_FACTORY[] = {
    {"PAROPLAV", 76, 2, 2, MODE_PLAY, ROOM_WATER, 96, 100, 2, {40, 60, 40, 50},
     {I(ROLE_PAD, SRC_ENGINE, 0, 0,   55, 0, 1, 0,   58, 24, 10, 1,   80, 70, 112, 96,   PATH_PASS, 10, 34, 10,   50, 24, 118, 70,   0, 0, 0, 60,  3, 1),
      I(ROLE_HIT, SRC_NOISE, 0, 0,    30, 0, 1, 0,   46, 40, 20, 2,   50, 80, 0, 90,     PATH_SWARM, 24, 40, 110,  30, 80, 70, 100,   0, 2, 0, 60,  0, 1),
      I(ROLE_LEAD, SRC_WT, 7, 70,     0, 0, 2, 7,    70, 12, 50, 2,   60, 70, 104, 80,   PATH_PASS, 8, 50, 20,     60, 20, 104, 80,   46, 0, 0, 60,  0, 1)},
     {L(LW_DRIFT, 30, 0), L(LW_SINE, 22, 0), L(LW_TRI, 40, 1)},
     {S(MS_LFO1, MD_CUT, 84, 1), S(MS_LFO2, MD_MORPH, 80, 3), S(MS_M1, MD_DIST, 100, 0), S(MS_M2, MD_ROOM, 100, 0),
      S(MS_M3, MD_SPEED, 104, 0), S(MS_M4, MD_TONE, 104, 1), S(MS_NEAR, MD_CUT, 84, 0), S0}},
    {"FORMULA 1", 140, 2, 4, MODE_PLAY, ROOM_FIELD, 40, 127, 2, {60, 30, 60, 40},
     {I(ROLE_LEAD, SRC_ENGINE, 0, 0,  92, 0, 1, 0,   112, 34, 20, 2,  4, 40, 120, 30,    PATH_ORBIT, 108, 40, 90,  64, 12, 120, 28,   80, 0, 0, 60,  0, 1),
      I(ROLE_PAD, SRC_WT, 0, 30,      0, 0, 3, 10,   60, 20, 30, 1,   60, 80, 90, 70,    PATH_STILL, 30, 34, 80,   64, 10, 72, 60,    0, 0, 0, 60,  0, 1),
      I(ROLE_ARP, SRC_FM, 0, 0,       52, 3, 1, 0,   92, 10, 30, 3,   0, 30, 30, 30,     PATH_STILL, 30, 24, 100,  64, 44, 78, 50,    0, 4, 60, 60,  0, 1)},
     {L(LW_SINE, 0x20, 1), L(LW_DRIFT, 50, 0), L(LW_SAW, 0x30, 1)},
     {S(MS_LFO1, MD_PITCH, 68, 1), S(MS_M1, MD_SPEED, 112, 1), S(MS_M2, MD_CUT, 110, 2), S(MS_M3, MD_TONE, 108, 1),
      S(MS_M4, MD_ROOM, 104, 0), S(MS_LFO2, MD_MORPH, 84, 2), S(MS_NEAR, MD_LEVEL, 74, 1), S0}},
    {"NINDZYA", 120, 4, 9, MODE_PLAY, ROOM_HALL, 70, 120, 2, {50, 60, 70, 40},
     {I(ROLE_HIT, SRC_NOISE, 0, 0,    60, 0, 1, 0,   104, 96, 40, 2,  0, 40, 0, 40,      PATH_PASS, 124, 5, 0,     64, 100, 127, 34,  0, 0, 0, 60,  0, 1),
      I(ROLE_HIT, SRC_BELL, 0, 0,     104, 0, 1, 0,  118, 10, 0, 3,   0, 50, 0, 60,      PATH_PASS, 124, 6, 0,     70, 100, 124, 44,   0, 0, 0, 60,  0, 1),
      I(ROLE_PAD, SRC_WT, 3, 40,      0, 0, 2, 5,    52, 30, 20, 1,   90, 80, 96, 100,   PATH_STILL, 20, 50, 110,  64, 30, 84, 100,   0, 0, 0, 60,  4, 1)},
     {L(LW_SH, 60, 0), L(LW_DRIFT, 30, 0), L(LW_SINE, 40, 0)},
     {S(MS_VEL, MD_CUT, 100, 1), S(MS_M1, MD_SPEED, 108, 0), S(MS_M2, MD_TONE, 108, 2), S(MS_LFO2, MD_MORPH, 90, 3),
      S(MS_M3, MD_DIST, 100, 0), S(MS_M4, MD_ROOM, 104, 0), S(MS_LFO1, MD_PITCH, 70, 2), S0}},
    {"PLAZMA", 100, 4, 1, MODE_PLAY, ROOM_TUNNEL, 60, 90, 2, {70, 50, 60, 50},
     {I(ROLE_PAD, SRC_NOISE, 0, 0,    90, 0, 1, 0,   96, 70, 20, 1,   60, 60, 110, 70,   PATH_ORBIT, 36, 16, 0,    64, 90, 110, 60,   0, 0, 0, 60,  3, 1),
      I(ROLE_LEAD, SRC_FM, 0, 0,      100, 1, 2, 4,  100, 40, 60, 2,  10, 60, 90, 50,    PATH_SWARM, 70, 20, 80,   64, 60, 90, 60,    30, 0, 0, 60,  0, 1),
      I(ROLE_HIT, SRC_NOISE, 0, 0,    20, 0, 1, 0,   120, 20, 0, 3,   0, 20, 0, 20,      PATH_BURST, 100, 10, 0,   64, 100, 70, 50,   0, 5, 0, 60,  0, 1)},
     {L(LW_DRIFT, 44, 0), L(LW_SH, 70, 0), L(LW_SINE, 24, 0)},
     {S(MS_LFO1, MD_TONE, 116, 1), S(MS_LFO2, MD_CUT, 90, 2), S(MS_M1, MD_TONE, 110, 1), S(MS_M2, MD_DIST, 100, 0),
      S(MS_M3, MD_SPEED, 108, 0), S(MS_M4, MD_ROOM, 104, 0), S(MS_LFO3, MD_PAN, 90, 1), S0}},
    {"KHURTOVYNA", 96, 2, 9, MODE_PLAY, ROOM_HALL, 100, 110, 2, {60, 50, 70, 60},
     {I(ROLE_HIT, SRC_BELL, 0, 0,     120, 0, 1, 0,  120, 0, 0, 4,    0, 40, 0, 50,      PATH_SWARM, 80, 20, 124,  80, 124, 90, 80,   0, 5, 0, 60,  0, 1),
      I(ROLE_PAD, SRC_NOISE, 0, 0,    10, 0, 1, 0,   54, 50, 0, 2,    90, 80, 110, 100,  PATH_ORBIT, 40, 50, 0,    70, 40, 86, 90,    0, 0, 0, 60,  0, 1),
      I(ROLE_ARP, SRC_WT, 3, 80,      0, 0, 1, 0,    100, 10, 20, 3,  0, 40, 40, 50,     PATH_PASS, 60, 30, 0,     64, 60, 70, 80,    0, 6, 90, 50,  0, 1)},
     {L(LW_DRIFT, 30, 0), L(LW_SINE, 16, 0), L(LW_SH, 50, 0)},
     {S(MS_LFO1, MD_CUT, 100, 2), S(MS_LFO2, MD_DIST, 84, 2), S(MS_M1, MD_SPEED, 108, 0), S(MS_M2, MD_TONE, 104, 1),
      S(MS_M3, MD_DIST, 100, 0), S(MS_M4, MD_ROOM, 104, 0), S(MS_LFO3, MD_MORPH, 96, 3), S0}},
    {"PIANO DALI", 84, 1, 0, MODE_PLAY, ROOM_CATHEDRAL, 110, 60, 2, {50, 60, 40, 60},
     {I(ROLE_ARP, SRC_PLUCK, 0, 0,    96, 0, 1, 0,   110, 0, 0, 2,    0, 70, 40, 70,     PATH_COME, 14, 8, 40,     64, 30, 110, 80,   0, 2, 50, 90,  0, 1),
      I(ROLE_PAD, SRC_WT, 4, 20,      0, 0, 2, 4,    40, 10, 10, 1,   100, 80, 100, 100, PATH_STILL, 20, 90, 90,   64, 10, 70, 110,   0, 0, 0, 60,  1, 1),
      I(ROLE_LEAD, SRC_BELL, 0, 0,    60, 0, 1, 0,   100, 0, 0, 3,    0, 70, 40, 80,     PATH_LEAVE, 20, 20, 40,   64, 20, 80, 90,    0, 0, 0, 60,  0, 1)},
     {L(LW_SINE, 12, 0), L(LW_DRIFT, 20, 0), L(LW_TRI, 0x40, 1)},
     {S(MS_M1, MD_DIST, 110, 0), S(MS_M2, MD_ROOM, 108, 0), S(MS_M3, MD_CUT, 108, 1), S(MS_M4, MD_TONE, 108, 1),
      S(MS_LFO1, MD_MORPH, 86, 2), S(MS_NEAR, MD_CUT, 90, 1), S0, S0}},
    {"KULI", 150, 4, 7, MODE_PLAY, ROOM_TUNNEL, 50, 127, 2, {70, 60, 60, 40},
     {I(ROLE_HIT, SRC_NOISE, 0, 0,    30, 0, 1, 0,   116, 70, 30, 2,  0, 30, 0, 30,      PATH_PASS, 127, 4, 0,     64, 127, 118, 40,  0, 4, 0, 60,  0, 1),
      I(ROLE_HIT, SRC_FM, 0, 0,       120, 7, 1, 0,  110, 30, 30, 3,  0, 30, 0, 30,      PATH_PASS, 127, 6, 0,     64, 127, 80, 50,   0, 0, 0, 60,  0, 1),
      I(ROLE_PAD, SRC_WT, 6, 30,      0, 0, 2, 8,    40, 30, 20, 1,   80, 80, 100, 90,   PATH_STILL, 20, 50, 90,   64, 20, 70, 80,    0, 0, 0, 60,  3, 1)},
     {L(LW_SH, 90, 0), L(LW_DRIFT, 40, 0), L(LW_SINE, 30, 0)},
     {S(MS_M1, MD_SPEED, 110, 0), S(MS_LFO1, MD_PITCH, 80, 1), S(MS_M2, MD_TONE, 108, 2), S(MS_M3, MD_DIST, 100, 0),
      S(MS_M4, MD_ROOM, 104, 0), S(MS_LFO2, MD_MORPH, 88, 3), S0, S0}},
    {"SVITLYAKY", 92, 7, 7, MODE_PLAY, ROOM_FIELD, 80, 70, 2, {50, 60, 60, 50},
     {I(ROLE_HIT, SRC_FM, 0, 0,       40, 5, 1, 0,   110, 10, 20, 4,  4, 50, 0, 60,      PATH_SWARM, 50, 24, 120,  80, 90, 86, 70,   0, 4, 0, 60,  0, 1),
      I(ROLE_PAD, SRC_WT, 2, 40,      0, 0, 3, 6,    56, 20, 20, 1,   100, 80, 100, 100, PATH_STILL, 20, 50, 100,  64, 20, 76, 90,    0, 0, 0, 60,  4, 1),
      I(ROLE_ARP, SRC_BELL, 0, 0,     70, 0, 1, 0,   100, 0, 0, 3,    0, 50, 0, 60,      PATH_ORBIT, 30, 30, 0,    64, 40, 70, 80,    0, 3, 70, 60,  0, 1)},
     {L(LW_DRIFT, 24, 0), L(LW_SINE, 14, 0), L(LW_SH, 40, 0)},
     {S(MS_LFO2, MD_MORPH, 100, 2), S(MS_LFO1, MD_TONE, 90, 1), S(MS_M1, MD_SPEED, 108, 0), S(MS_M2, MD_MORPH, 108, 2),
      S(MS_M3, MD_DIST, 100, 0), S(MS_M4, MD_ROOM, 104, 0), S0, S0}},
    {"SOBOR", 66, 2, 7, MODE_PLAY, ROOM_CATHEDRAL, 120, 50, 2, {40, 70, 50, 60},
     {I(ROLE_PAD, SRC_WT, 2, 60,      0, 0, 3, 9,    66, 10, 20, 1,   110, 90, 110, 110, PATH_STILL, 20, 70, 120,  64, 10, 90, 110,   0, 0, 0, 60,  1, 1),
      I(ROLE_LEAD, SRC_WT, 4, 50,     0, 0, 2, 4,    80, 10, 30, 2,   40, 70, 100, 90,   PATH_COME, 10, 40, 20,    80, 20, 90, 100,   50, 0, 0, 60,  0, 1),
      I(ROLE_ARP, SRC_BELL, 0, 0,     70, 0, 1, 0,   100, 0, 0, 3,    0, 60, 30, 80,     PATH_ORBIT, 16, 60, 0,    90, 20, 66, 110,   0, 1, 40, 70,  0, 1)},
     {L(LW_SINE, 10, 0), L(LW_DRIFT, 18, 0), L(LW_TRI, 0x50, 1)},
     {S(MS_LFO1, MD_MORPH, 96, 1), S(MS_LFO2, MD_CUT, 84, 2), S(MS_M1, MD_DIST, 108, 0), S(MS_M2, MD_ROOM, 108, 0),
      S(MS_M3, MD_MORPH, 108, 1), S(MS_M4, MD_TONE, 104, 3), S0, S0}},
    {"HLYBYNA", 70, 2, 9, MODE_PLAY, ROOM_WATER, 110, 90, 2, {50, 60, 60, 50},
     {I(ROLE_PAD, SRC_ENGINE, 0, 0,   30, 0, 1, 0,   44, 30, 10, 0,   100, 80, 110, 110, PATH_STILL, 10, 30, 60,   20, 30, 112, 90,   0, 0, 0, 60,  3, 1),
      I(ROLE_LEAD, SRC_WT, 1, 30,     0, 0, 2, 6,    70, 20, 40, 2,   60, 70, 100, 90,   PATH_COME, 12, 30, 20,    40, 30, 90, 100,   60, 0, 0, 60,  0, 1),
      I(ROLE_HIT, SRC_NOISE, 0, 0,    20, 0, 1, 0,   90, 100, 60, 3,  0, 30, 0, 30,      PATH_RISE, 40, 20, 80,    30, 80, 64, 100,   0, 3, 0, 60,  0, 1)},
     {L(LW_DRIFT, 20, 0), L(LW_SINE, 12, 0), L(LW_SH, 30, 0)},
     {S(MS_LFO1, MD_CUT, 96, 1), S(MS_LFO2, MD_MORPH, 96, 2), S(MS_M1, MD_DIST, 108, 0), S(MS_M2, MD_CUT, 108, 0),
      S(MS_M3, MD_SPEED, 104, 0), S(MS_M4, MD_ROOM, 104, 0), S(MS_LFO3, MD_PITCH, 70, 3), S0}},
    {"PTAKHY", 112, 1, 7, MODE_DIALOG, ROOM_FIELD, 70, 80, 1, {60, 60, 60, 50},
     {I(ROLE_LEAD, SRC_FM, 0, 0,      60, 3, 1, 0,   110, 20, 40, 4,  2, 40, 80, 40,     PATH_ORBIT, 50, 30, 0,    90, 40, 96, 60,    24, 0, 0, 60,  0, 1),
      I(ROLE_LEAD, SRC_WT, 3, 60,     0, 0, 1, 0,    90, 20, 30, 3,   4, 50, 80, 50,     PATH_SWARM, 40, 36, 90,   60, 40, 96, 70,    30, 0, 0, 60,  0, 1),
      I(ROLE_PAD, SRC_WT, 2, 30,      0, 0, 2, 5,    50, 10, 10, 1,   100, 80, 100, 100, PATH_STILL, 20, 70, 100,  64, 10, 60, 90,    0, 0, 0, 60,  4, 1)},
     {L(LW_SINE, 60, 0), L(LW_DRIFT, 30, 0), L(LW_SINE, 14, 0)},
     {S(MS_LFO1, MD_PITCH, 70, 1), S(MS_LFO2, MD_MORPH, 92, 2), S(MS_M1, MD_SPEED, 108, 0), S(MS_M2, MD_TONE, 108, 1),
      S(MS_M3, MD_DIST, 100, 0), S(MS_M4, MD_ROOM, 104, 0), S0, S0}},
    {"OBRIY", 174, 2, 9, MODE_PLAY, ROOM_HALL, 70, 100, 2, {60, 60, 60, 50},
     {I(ROLE_ARP, SRC_WT, 0, 40,      0, 0, 3, 8,    84, 50, 70, 2,   0, 40, 40, 30,     PATH_ORBIT, 90, 24, 0,    64, 20, 96, 50,    0, 4, 40, 50,  0, 1),
      I(ROLE_PAD, SRC_WT, 1, 60,      0, 0, 3, 10,   60, 20, 30, 1,   80, 80, 100, 90,   PATH_STILL, 20, 50, 110,  64, 10, 70, 90,    0, 0, 0, 60,  0, 1),
      I(ROLE_LEAD, SRC_FM, 0, 0,      70, 1, 2, 5,   96, 30, 40, 2,   10, 60, 100, 60,   PATH_PASS, 30, 24, 30,    64, 20, 96, 70,    40, 0, 0, 60,  0, 1)},
     {L(LW_SAW, 0x20, 1), L(LW_SINE, 0x40, 1), L(LW_DRIFT, 30, 0)},
     {S(MS_LFO1, MD_CUT, 96, 1), S(MS_LFO2, MD_MORPH, 92, 2), S(MS_M1, MD_CUT, 110, 1), S(MS_M2, MD_SPEED, 108, 1),
      S(MS_M3, MD_DIST, 100, 0), S(MS_M4, MD_ROOM, 104, 0), S(MS_LFO3, MD_TONE, 90, 3), S0}},
};
#define PS_NFACTORY (sizeof PS_FACTORY / sizeof PS_FACTORY[0])
#undef I
#undef OFF
#undef L
#undef S
#undef S0

/* each factory scene's effects: DRIVE, ECHO (1/16 .. 3/8), FEEDBACK, ECHO MIX, ROOM MIX (64 as built), TONE (127 open),
 * LEVEL (64 as is: the scenes brought near one loudness, measured with a held three-note chord) */
static const uint8_t PS_FACTORY_FX[PS_NFACTORY][8] = {
    {0, 6, 40, 20, 64, 127, 33},
    {20, 3, 30, 15, 56, 127, 72},
    {10, 0, 50, 30, 70, 127, 255},
    {60, 1, 45, 25, 60, 127, 33},
    {0, 2, 70, 40, 72, 120, 104},
    {0, 7, 55, 35, 72, 127, 114},
    {30, 0, 35, 25, 50, 127, 150},
    {0, 4, 65, 40, 70, 127, 114},
    {0, 6, 50, 20, 90, 110, 85},
    {15, 7, 60, 30, 80, 100, 30},
    {0, 2, 50, 30, 66, 127, 119},
    {0, 5, 70, 45, 80, 115, 71}
};

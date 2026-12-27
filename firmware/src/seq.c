/* ROCKET ABYSS: the arpeggiator, the phrase recorder and the tempo (included in ui.c, before the notes' handling).
 *
 * TEMPO (PHRASE page, K4; a setting): 24 ticks a quarter note, from the FM-1's millisecond clock; a MIDI clock coming
 * in takes over (its ticks), START puts everything back on the downbeat. With CLOCK SYNC on (MIDI page; on by default
 * here) the LFOs and the delays take note divisions from it too.
 *
 * ARP (ARP button; SEQ turns it on and off): the keys held are not played, the arp plays them one after another:
 * UP, DOWN, UP DOWN, RANDOM, ORDER (as pressed), CHORD (all together, on every step); RATE 1/4 .. 1/32 with triplets,
 * OCTAVES 1..4 going up, GATE how long each note sounds. LATCH (PHRASE page): let go, the notes go on; the next key
 * pressed after letting go of all starts a new chord. SWING (PHRASE page) pushes every second step late.
 *
 * PHRASE (REC): a tap arms it; it records from the next bar for LENGTH bars (1, 2, 4, 8) what is played (the keys or
 * the arp), then plays it round. REC while it plays: overdub on, again: off. REC held 0.7 s: the phrase gone. The keys
 * still play over it. */

#define SQ_BAR 96u                                /* ticks a bar (4/4) */
#define PH_N 160u                                 /* notes a phrase holds (on and off each) */
enum { PH_OFF, PH_ARM, PH_REC, PH_PLAY, PH_DUB };

static struct {
    uint32_t tk, acc, last_ms;                    /* ticks since the start; the millisecond clock's remainder */
    uint8_t held[16], nheld;                      /* the arp's notes, as pressed */
    uint8_t keys_down;                            /* how many of them are held now (LATCH: 0 means the next starts anew) */
    int32_t idx, dir;                             /* where the arp is in its order */
    int16_t cur;                                  /* the note it is sounding (-1 none); CHORD: -2 */
    uint32_t off_tk, step_tk, nstep;              /* when that note ends; when the next step falls; steps so far */
    uint8_t last_mode;                            /* SEQ: the mode it turns back on */
    uint32_t rec_ms;                              /* REC pressed: when (0: not) */
    uint32_t rnd;
} sq = {0, 0, 0, {0}, 0, 0, 0, 1, -1, 0, 0, 0, 0, 0, 0x2545F491u};

static struct {
    uint8_t st;
    uint32_t start, len;                          /* its first tick; its length in ticks */
    uint16_t n;
    struct { uint16_t pos; uint8_t note, on; } ev[PH_N];
    uint32_t sounding[4];                         /* the notes it has on now */
} ph;

/* a note sounding, apart from the keys' stack: the arp's and the phrase's (VOICES 2..4: a voice each; MONO: the one) */
static void snd(uint32_t n, uint32_t on)
{
    if (nvoices() > 1u) {
        if (on) poly_on(n); else poly_off(n);
        return;
    }
    if (on) {
        ab.note = (uint8_t)n;
        ab.trig++;
        ab.gate = 1;
    } else if (ab.note == n)
        ab.gate = ui.nstack && !ab.p[P_ARPMODE] ? 1u : 0u;   /* (a key still held: it goes on sounding) */
}

/* ------------------------------------------------------------- phrase --- */
static void ph_rec(uint32_t n, uint32_t on)
{
    if ((ph.st != PH_REC && ph.st != PH_DUB) || ph.n >= PH_N || !ph.len)
        return;
    ph.ev[ph.n].pos = (uint16_t)((sq.tk - ph.start) % ph.len);
    ph.ev[ph.n].note = (uint8_t)n;
    ph.ev[ph.n].on = (uint8_t)on;
    ph.n++;
}
static void ph_release_all(void)
{
    uint32_t n;
    for (n = 0; n < 128u; n++)
        if ((ph.sounding[n >> 5] >> (n & 31u)) & 1u)
            snd(n, 0);
    ph.sounding[0] = ph.sounding[1] = ph.sounding[2] = ph.sounding[3] = 0;
}
static void ph_clear(void)
{
    ph_release_all();
    ph.st = PH_OFF;
    ph.n = 0;
}
static void ph_tap(void)
{
    switch (ph.st) {
    case PH_OFF: ph.st = PH_ARM; ph.n = 0; break;  /* (from the next bar) */
    case PH_ARM: ph.st = PH_OFF; break;
    case PH_REC: ph.st = PH_PLAY; break;            /* (closed early: what is in it plays round) */
    case PH_PLAY: ph.st = PH_DUB; break;
    case PH_DUB: ph.st = PH_PLAY; break;
    }
}
static void ph_tick(void)
{
    uint32_t pos, i;
    if (ph.st == PH_ARM && sq.tk % SQ_BAR == 0u) {
        ph.st = PH_REC;
        ph.start = sq.tk;
        ph.len = SQ_BAR << (ab.p[P_PHLEN] & 3);
        ph.n = 0;
    }
    if (ph.st == PH_REC && sq.tk - ph.start >= ph.len)
        ph.st = PH_PLAY;
    if (ph.st != PH_PLAY && ph.st != PH_DUB)
        return;
    pos = (sq.tk - ph.start) % ph.len;
    if (pos == 0u)
        ph_release_all();                          /* (round again: nothing left hanging) */
    for (i = 0; i < ph.n; i++)
        if (ph.ev[i].pos == pos) {
            uint32_t n = ph.ev[i].note;
            if (ph.ev[i].on) ph.sounding[n >> 5] |= 1u << (n & 31u);
            else if (!((ph.sounding[n >> 5] >> (n & 31u)) & 1u)) continue;
            else ph.sounding[n >> 5] &= ~(1u << (n & 31u));
            snd(n, ph.ev[i].on);
        }
}

/* ------------------------------------------------------------- arp --- */
static void arp_stop(void)
{
    uint32_t i;
    if (sq.cur >= 0) { snd((uint32_t)sq.cur, 0); ph_rec((uint32_t)sq.cur, 0); }
    else if (sq.cur == -2)
        for (i = 0; i < sq.nheld; i++) { snd(sq.held[i], 0); ph_rec(sq.held[i], 0); }
    sq.cur = -1;
}
static void arp_key(uint32_t n, uint32_t down)
{
    uint32_t i, j;
    if (down) {
        if (!sq.keys_down && ab.p[P_LATCH]) {     /* LATCH: the first key after letting go: a new chord */
            arp_stop();
            sq.nheld = 0;
        }
        sq.keys_down++;
        for (i = 0; i < sq.nheld; i++)
            if (sq.held[i] == n) return;
        if (sq.nheld == sizeof sq.held) {
            for (i = 1; i < sq.nheld; i++) sq.held[i - 1u] = sq.held[i];
            sq.nheld--;
        }
        sq.held[sq.nheld++] = (uint8_t)n;
        if (sq.nheld == 1u) {                      /* the first: it starts on the next tick of its rate */
            sq.idx = 0, sq.dir = 1, sq.nstep = 0;
            sq.step_tk = sq.tk;
        }
        return;
    }
    if (sq.keys_down) sq.keys_down--;
    if (ab.p[P_LATCH] && ab.p[P_ARPMODE])
        return;                                    /* (latched: it stays) */
    for (i = j = 0; i < sq.nheld; i++)
        if (sq.held[i] != n) sq.held[j++] = sq.held[i];
    sq.nheld = (uint8_t)j;
    if (!sq.nheld)
        arp_stop();
}
/* the arp turned on or off with keys held: on, they become its chord; off, they sound as keys again */
static void arp_switch(uint32_t on)
{
    uint32_t i;
    if (on) {
        if (nvoices() > 1u) poly_all_off(); else ab.gate = 0;
        sq.nheld = 0; sq.keys_down = 0;
        for (i = 0; i < ui.nstack; i++) arp_key(ui.stack[i], 1);
    } else {
        arp_stop();
        sq.nheld = 0; sq.keys_down = 0;
        if (nvoices() > 1u) { for (i = 0; i < ui.nstack; i++) poly_on(ui.stack[i]); }
        else if (ui.nstack) voice_update(1);
    }
}
static uint32_t arp_next(void)                     /* the next note of the order (the octaves included) */
{
    uint8_t s[16];
    uint32_t i, j, n = sq.nheld, oct = (uint32_t)(ab.p[P_ARPOCT] < 1 ? 1 : ab.p[P_ARPOCT]), tot = n * oct, k;
    int32_t mode = ab.p[P_ARPMODE];
    for (i = 0; i < n; i++) s[i] = sq.held[i];
    if (mode != 5)                                 /* (not ORDER: low to high) */
        for (i = 1; i < n; i++)
            for (j = i; j > 0 && s[j - 1u] > s[j]; j--) { uint8_t t = s[j]; s[j] = s[j - 1u]; s[j - 1u] = t; }
    if (mode == 4) {                               /* RANDOM */
        sq.rnd ^= sq.rnd << 13; sq.rnd ^= sq.rnd >> 17; sq.rnd ^= sq.rnd << 5;
        k = sq.rnd % tot;
    } else if (mode == 2) {                        /* DOWN */
        k = tot - 1u - (uint32_t)sq.idx % tot;
        sq.idx++;
    } else if (mode == 3 && tot > 1u) {            /* UP DOWN (the ends not twice) */
        uint32_t per = 2u * tot - 2u, p = (uint32_t)sq.idx % per;
        k = p < tot ? p : per - p;
        sq.idx++;
    } else {                                       /* UP, ORDER */
        k = (uint32_t)sq.idx % tot;
        sq.idx++;
    }
    i = s[k % n] + 12u * (k / n);
    return i > 127u ? 127u : i;
}
static void arp_tick(void)
{
    int32_t mode = ab.p[P_ARPMODE];
    uint32_t rate = AB_RATE_TK[ab.p[P_ARPRATE] % 6], gate, i;
    if (sq.cur != -1 && sq.tk >= sq.off_tk)
        arp_stop();
    if (!mode || !sq.nheld || sq.tk < sq.step_tk)
        return;
    if (sq.cur != -1)
        arp_stop();
    gate = rate * (uint32_t)ab.p[P_ARPGATE] / 100u;
    sq.off_tk = sq.tk + (gate ? gate : 1u);
    if (mode == 6) {                               /* CHORD: all of them */
        for (i = 0; i < sq.nheld; i++) { snd(sq.held[i], 1); ph_rec(sq.held[i], 1); }
        sq.cur = -2;
    } else {
        uint32_t n = arp_next();
        snd(n, 1);
        ph_rec(n, 1);
        sq.cur = (int16_t)n;
    }
    sq.nstep++;                                    /* the next step: a rate on, every second one swung late */
    sq.step_tk = (sq.tk / rate) * rate + rate;
    if ((sq.nstep & 1u) && ab.p[P_SWING])
        sq.step_tk += rate * (uint32_t)ab.p[P_SWING] / 100u;
}

/* ------------------------------------------------------------- the clock --- */
static void sq_tick(void)
{
    arp_tick();
    ph_tick();
    sq.tk++;
}
/* TEMPO's ticks come from the audio: counted in samples as each block is made, so a step falls within a block
 * (0.7 ms) of its time however long the screen takes to draw (the ticks once came from the main loop, which the
 * pictures hold up for tens of milliseconds: the steps came in bursts and the groove wobbled). The UI holds them
 * back (sq_lock) while it changes the notes itself; they come a block later. A MIDI clock coming in: its ticks. */
static volatile uint8_t sq_lock;
static volatile uint32_t sq_pend;
static uint32_t sq_iacc;
static void sq_isr(uint32_t n)                     /* (the audio, before each block) */
{
    uint32_t bpm = (uint32_t)(ab.p[P_TEMPO] < 40 ? 40 : ab.p[P_TEMPO]);
    if (ui.ck_n) { sq_iacc = 0; return; }
    sq_iacc += n * bpm * 24u;
    while (sq_iacc >= 60u * AB_FS) { sq_iacc -= 60u * AB_FS; sq_pend++; }
    if (sq_pend > 8u) sq_pend = 8u;                /* (held back long: not a burst) */
    if (!sq_lock)
        while (sq_pend) { sq_pend--; sq_tick(); }
}
static void sq_time(void) {}

/* ROCKET PETRI: the pictures are a laboratory. (Included in vis.c's place for the PETRI build's own pages.)
 *
 * The colony: up to 56 cells live in the big dish (CULTURE, CRISIS). GROW feeds them: they divide (a daughter beside
 * the mother) towards a population as big as GROW and the sound allow, and above it the oldest die (shrink, fade).
 * MUTATE: a daughter now and then of another species (another colour); CRISIS's second culture is a fourth species
 * that competes. FORM draws them together into colonies or apart. Each culture lives in its own way: MOSS in threads,
 * SPORE on a grid, INDIGO wandering, BLOOM as prey and predators whose numbers follow the sound's own model, PETAL in
 * rings, PHYSARUM linked into a network, PHAGE attacked by viruses (the infected burst into more), MYCELIUM growing
 * hyphae, DIATOM as shells, LUX in a glowing swirl. The membrane (the filter's cutoff) closes round them; ACID (drive)
 * burns their edges, the RADIATION (LFO 1) flashes and mutates.
 *
 * The lab: four small dishes, one a voice; a note born in a dish blooms it, and every step of the arp or the phrase
 * sends a wave of virus from the dish that sounded last to the one that sounds now.
 *
 * The chemistry: ACID bubbles, SPORES (the delay) that copy themselves along their trail, AGAR (the reverb) a gel that
 * ripples, RADIATION / UV / MUTAGEN (the LFOs) a pulsing trefoil and particle tracks. */

#define CL_N 56
typedef struct { int16_t x, y, vx, vy; uint8_t r, sp, life, dying, inf, age; } cell_t;
static cell_t cl[CL_N];
static uint32_t cl_t, cl_rng = 0x9E3779B9u, cl_seen_cult = 99;
static int32_t cl_rs16(void);
static uint32_t isqrt_(uint32_t v) { uint32_t r = 0, b = 1u << 30; while (b > v) b >>= 2; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return r; }
static uint32_t cl_rand(void) { uint32_t x = cl_rng; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return cl_rng = x; }
static const uint16_t SPC[4] = {C_MAG, C_CYN, C_WHT, C_VIO};   /* the species' colours (the build's palette) */

static void disc(int32_t cx, int32_t cy, int32_t rad, uint16_t c, uint32_t a)
{
    int32_t y, x, r2 = rad * rad;
    for (y = -rad; y <= rad; y++)
        for (x = -rad; x <= rad; x++)
            if (x * x + y * y <= r2) vpix(cx + x, cy + y, c, a);
}
static int32_t cl_alive(void) { int32_t i, n = 0; for (i = 0; i < CL_N; i++) n += cl[i].life && !cl[i].dying; return n; }
static void cl_seed(void)
{
    int32_t i;
    for (i = 0; i < CL_N; i++) cl[i].life = 0;
    for (i = 0; i < 6; i++) {
        cell_t *c = &cl[i];
        c->x = (int16_t)((int32_t)(cl_rand() % 2000u) - 1000); c->y = (int16_t)((int32_t)(cl_rand() % 2000u) - 1000);
        c->vx = c->vy = 0; c->r = 3; c->sp = 0; c->life = 255; c->dying = 0; c->inf = 0; c->age = 0;
    }
}
/* one step of the colony (about 30 a second); positions in thousandths of the dish's radius */
static void cl_step(int32_t lvl)
{
    int32_t cult = ab.p[P_CULT], grow = ab.p[P_GROW], form = ab.p[P_FORM], mut = ab.p[P_MUTATE], i, j;
    int32_t alive = cl_alive(), target = 4 + grow * 40 / 100 + lvl / 12, membrane = 450 + ab.p[P_CUTOFF] * 550 / 127;
    int32_t nsp = 1 + (mut > 10) + (mut > 55), acid = ab.p[P_DRIVE];
    if ((uint32_t)cult != cl_seen_cult) { cl_seen_cult = (uint32_t)cult; cl_seed(); }
    cl_t++;
    if (target > CL_N - 4) target = CL_N - 4;
    if (cult == 4) {                                   /* BLOOM: the prey and the predators, as many as the model says */
        const cu_t *s = &cu_st[0][0];
        target = 6 + (s->x >> 9) + (s->y >> 9);
        if (target > CL_N - 4) target = CL_N - 4;
    }
    /* births */
    if (alive < target && (int32_t)(cl_rand() % 100u) < 8 + grow / 2) {
        int32_t m = (int32_t)(cl_rand() % CL_N), free = -1;
        for (i = 0; i < CL_N && free < 0; i++) if (!cl[i].life) free = i;
        for (i = 0; i < CL_N && !(cl[m].life && !cl[m].dying && !cl[m].inf); i++) m = (m + 1) % CL_N;
        if (free >= 0 && cl[m].life) {
            cell_t *c = &cl[free], *p = &cl[m];
            int32_t a = (int32_t)(cl_rand() & 1023u);
            *c = *p;
            c->x = (int16_t)(p->x + ((cs(a) * 60) >> 15)); c->y = (int16_t)(p->y + ((sn(a) * 60) >> 15));
            c->vx = (int16_t)((cs(a) * 8) >> 15); c->vy = (int16_t)((sn(a) * 8) >> 15);
            c->age = 0; c->life = 255; c->inf = 0;
            if ((int32_t)(cl_rand() % 100u) < mut / 3) c->sp = (uint8_t)((p->sp + 1u) % (uint32_t)nsp);   /* a mutant */
            if (ab.p[P_CULT2] && (cl_rand() & 7u) == 0u) c->sp = 3;                                       /* CRISIS */
            if (cult == 4) c->sp = (uint8_t)((cl_rand() % (uint32_t)(target + 1)) < (uint32_t)(cu_st[0][0].y >> 9) ? 1u : 0u);
        }
    }
    /* deaths: the colony too big, or GROW starving it */
    if ((alive > target + 2 || (grow < 8 && alive > 2)) && (cl_rand() & 3u) == 0u) {
        int32_t old = -1, oa = -1;
        for (i = 0; i < CL_N; i++) if (cl[i].life && !cl[i].dying && cl[i].age > oa) { oa = cl[i].age; old = i; }
        if (old >= 0) cl[old].dying = 1;
    }
    /* RADIATION: at the LFO's peak, a flash of mutations */
    if (ab.p[P_L1DEPTH] > 20 && lfo_at((uint32_t)ab.p[P_L1WAVE], st.lfo_ph[0] >> 22, 0) > 30000)
        for (i = 0; i < CL_N; i++) if (cl[i].life && (cl_rand() % 200u) < (uint32_t)ab.p[P_L1DEPTH] / 4u) cl[i].sp = (uint8_t)(cl_rand() % (uint32_t)nsp);
    /* PHAGE: the infected burst */
    for (i = 0; i < CL_N; i++) {
        cell_t *c = &cl[i];
        if (!c->life) continue;
        if (c->age < 255) c->age++;
        if (c->dying) { c->life = c->life > 18 ? (uint8_t)(c->life - 18) : 0; continue; }
        if (c->inf && ++c->inf > 40) { c->dying = 1; }
        if (cult == 7 && !c->inf && (cl_rand() % 1000u) < (uint32_t)(cu_st[0][0].y >> 6)) c->inf = 1;
    }
    /* movement: each culture its own way; FORM pulls them together */
    for (i = 0; i < CL_N; i++) {
        cell_t *c = &cl[i];
        int32_t fx = 0, fy = 0, d, nx = 0, ny = 0, nd = 1 << 30;
        if (!c->life) continue;
        for (j = 0; j < CL_N; j++) {                   /* the nearest other, kept a cell apart */
            int32_t dx, dy, dd;
            if (j == i || !cl[j].life) continue;
            dx = cl[j].x - c->x; dy = cl[j].y - c->y; dd = dx * dx + dy * dy;
            if (dd < nd) { nd = dd; nx = dx; ny = dy; }
            if (dd < 130 * 130) { int32_t push = 130 - (int32_t)isqrt_(dd); fx -= dx * push / 260; fy -= dy * push / 260; }   /* (a cell's room) */
        }
        if (nd > 160 * 160 && nd < (1 << 30)) { fx += nx * form / 2500; fy += ny * form / 2500; }   /* FORM: towards the others */
        switch (cult) {
        case 2: c->x = (int16_t)((c->x + 64) / 128 * 128); c->y = (int16_t)((c->y + 64) / 128 * 128); break;   /* SPORE: the grid */
        case 3: fx += cl_rs16() / 600; fy += cl_rs16() / 600; break;                                         /* INDIGO: wander */
        case 5: { int32_t rr = 200 + (int32_t)(c->sp) * 220, cur = 1 + (c->x * c->x + c->y * c->y) / 1000;    /* PETAL: rings */
                  d = rr * rr / 1000 - cur; fx += c->x * d / 4000; fy += c->y * d / 4000; break; }
        case 10: fx += -c->y / 30; fy += c->x / 30; break;                                                   /* LUX: a swirl */
        default: fx += (int32_t)(cl_rand() % 9u) - 4; fy += (int32_t)(cl_rand() % 9u) - 4; break;
        }
        if (acid) { fx += (int32_t)(cl_rand() % 31u) * acid / 100 - 15 * acid / 100; fy += (int32_t)(cl_rand() % 31u) * acid / 100 - 15 * acid / 100; }
        c->vx = (int16_t)((c->vx * 3 + fx) / 4); c->vy = (int16_t)((c->vy * 3 + fy) / 4);
        if (cult != 2) { c->x = (int16_t)(c->x + c->vx); c->y = (int16_t)(c->y + c->vy); }
        d = (c->x * c->x + c->y * c->y) / 1000;        /* the membrane: back inside */
        if (d > membrane * membrane / 1000) { c->x = (int16_t)(c->x * 95 / 100); c->y = (int16_t)(c->y * 95 / 100); }
        c->r = (uint8_t)(2 + (c->age < 30 ? c->age / 15 : 2) + (c->sp == 3));
    }
}
static int32_t cl_rs16(void) { return (int32_t)(cl_rand() >> 16) - 32768; }

/* the big dish: rim, agar, membrane, the colony (and the culture's own marks) */
static void art_colony(const rect_t *r, uint32_t t, int32_t lvl)
{
    int32_t cx = r->x + r->w / 2, cy = r->y + r->h / 2, R = (r->w < r->h ? r->w : r->h) * 46 / 100, i, j, cult = ab.p[P_CULT];
    int32_t mem = R * (450 + ab.p[P_CUTOFF] * 550 / 127) / 1000, k;
    static uint32_t last;
    (void)t;
    if (fm1_ms - last >= 30u) { last = fm1_ms; cl_step(lvl); }
    gfx_ellipse(cx, cy, R, R, 48, 0, C_CYND, VA(14));                 /* the dish */
    gfx_ellipse(cx, cy, R - 2, R - 2, 48, 0, C_CYND, VA(7));
    for (k = 0; k < ab.p[P_RMIX] / 25; k++)                             /* AGAR: the gel's rings */
        gfx_ellipse(cx, cy, R * (40 + k * 18 + (int32_t)(cl_t % 18u)) / 100, R * (40 + k * 18 + (int32_t)(cl_t % 18u)) / 100, 40, 0, C_CYND, VA(4));
    gfx_ellipse(cx, cy, mem, mem, 40, (uint32_t)cl_t * 3u, C_VIO, VA(6 + lvl / 40));   /* the membrane */
    for (i = 0; i < CL_N; i++) {                       /* the culture's links: threads, network, hyphae */
        const cell_t *a = &cl[i];
        if (!a->life || (cult != 1 && cult != 6 && cult != 8)) continue;
        for (j = i + 1; j < CL_N; j++) {
            const cell_t *b = &cl[j];
            int32_t dx = b->x - a->x, dy = b->y - a->y;
            if (!b->life || dx * dx + dy * dy > (cult == 6 ? 300 * 300 : 180 * 180)) continue;
            vline(cx + a->x * R / 1000, cy + a->y * R / 1000, cx + b->x * R / 1000, cy + b->y * R / 1000,
                  cult == 8 ? C_WHT : SPC[a->sp], cult == 6 ? 6 : 5);
        }
        if (cult == 8 && (a->age & 7u) == 0u) {            /* MYCELIUM: a hypha reaching out */
            int32_t ang = (int32_t)(i * 97u + cl_t * 2u) & 1023, len = 6 + ab.p[P_GROW] / 10;
            vline(cx + a->x * R / 1000, cy + a->y * R / 1000, cx + a->x * R / 1000 + ((cs(ang) * len) >> 15),
                  cy + a->y * R / 1000 + ((sn(ang) * len) >> 15), C_WHT, 7);
        }
    }
    for (i = 0; i < CL_N; i++) {                       /* the cells */
        const cell_t *c = &cl[i];
        int32_t x = cx + c->x * R / 1000, y = cy + c->y * R / 1000, rad = c->r * (c->dying ? c->life : 255) / 255 + (lvl > 160);
        uint32_t a = c->dying ? (uint32_t)c->life / 20u : 12u;
        uint16_t col = c->inf ? C_MAG : SPC[c->sp];
        if (!c->life) continue;
        if (cult == 9) {                               /* DIATOM: shells */
            gfx_ellipse(x, y, rad + 2, rad + 2, 6, (uint32_t)i * 40u, col, VA(a));
            vline(x - rad, y, x + rad, y, col, a / 2);
        } else if (cult == 2) {
            gfx_fill(x - rad, y - rad, rad * 2, rad * 2, col);
        } else {                                    /* a cell: thin body, a wall, a nucleus; rods for some */
            int32_t rod = cult == 3 || cult == 7 || cult == 1, ang = rod ? (int32_t)(((uint32_t)(c->vx * 7 + c->vy * 13 + i * 64)) & 1023u) : 0;
            disc(x, y, rad - 1 > 0 ? rad - 1 : 1, col, a / 3);
            gfx_ellipse(x, y, rad + rod * 2, rad - rod, 12, (uint32_t)ang, col, VA(a));
            vpix(x, y, C_WHT, a);
            if (c->age < 8) gfx_ellipse(x, y, rad + 3, rad + 2, 10, 0, col, VA(5));   /* (just divided) */
        }
        if (ab.p[P_DRIVE] > 30 && (cl_t + (uint32_t)i) % 5u == 0u)                    /* ACID: burnt edges */
            gfx_ellipse(x, y, rad + 1, rad + 1, 8, 0, C_MAG, VA(ab.p[P_DRIVE] / 8));
    }
    if (cult == 7)                                      /* PHAGE: the viruses themselves */
        for (k = 0; k < 6 + (cu_st[0][0].y >> 10); k++) {
            int32_t a = (int32_t)((uint32_t)k * 173u + cl_t * 9u) & 1023, rr = R * (int32_t)(30 + (vh((uint32_t)k) % 60u)) / 100;
            int32_t x = cx + ((cs(a) * rr) >> 15), y = cy + ((sn(a) * rr) >> 15);
            gfx_ellipse(x, y, 2, 2, 6, 0, C_MAG, VA(12));
            vline(x, y + 2, x, y + 5, C_MAG, 8);
        }
    if (cult == 10)                                     /* LUX: the light at the heart */
        for (k = 0; k < 3; k++) gfx_ellipse(cx, cy, 4 + k * 4 + lvl / 30, 4 + k * 4 + lvl / 30, 16, 0, C_WHT, VA(10 - k * 3));
    if (ab.p[P_L1DEPTH] > 20 && lfo_at((uint32_t)ab.p[P_L1WAVE], st.lfo_ph[0] >> 22, 0) > 30000)
        gfx_ellipse(cx, cy, R + 3, R + 3, 48, 0, C_WHT, VA(10));          /* RADIATION's flash */
}

/* the lab: four dishes, one a voice, and the waves between them */
static struct { uint8_t trig[AB_NV], last; uint32_t born[AB_NV]; struct { uint8_t from, to; uint32_t t0; } w[8]; uint8_t nw; } lab;
static void art_lab(const rect_t *r, uint32_t t, int32_t lvl)
{
    int32_t k, n = (int32_t)nvoices(), cx[4], cy[4], R = (r->w < r->h ? r->w : r->h) * 18 / 100;
    (void)t;
    if (n < 2) n = 4;                                   /* (MONO: the four dishes still, the note moving round) */
    for (k = 0; k < 4; k++) {
        int32_t a = k * 256 + 128;
        cx[k] = r->x + r->w / 2 + ((cs(a) * (r->w * 31 / 100)) >> 15);
        cy[k] = r->y + r->h / 2 + ((sn(a) * (r->h * 31 / 100)) >> 15);
    }
    for (k = 0; k < (int32_t)AB_NV && k < 4; k++) {
        uint32_t tr = nvoices() > 1u ? ab.vtrig[k] : ab.trig;
        int32_t dish = nvoices() > 1u ? k : (int32_t)(ab.note % 4u);
        if ((uint8_t)tr != lab.trig[k]) {               /* a note born: this dish blooms, a wave comes to it */
            lab.trig[k] = (uint8_t)tr;
            lab.born[dish] = fm1_ms;
            if (lab.last != dish) {
                lab.w[lab.nw & 7u].from = lab.last; lab.w[lab.nw & 7u].to = (uint8_t)dish; lab.w[lab.nw & 7u].t0 = fm1_ms; lab.nw++;
            }
            lab.last = (uint8_t)dish;
        }
        if (nvoices() <= 1u) break;
    }
    for (k = 0; k < 4; k++) {                           /* the dishes */
        uint32_t age = fm1_ms - lab.born[k];
        int32_t bloom = age < 400u ? (int32_t)(400u - age) / 40 : 0, c;
        gfx_ellipse(cx[k], cy[k], R, R, 32, 0, C_CYND, VA(14));
        for (c = 0; c < 9; c++) {                        /* its little colony, bigger as it blooms */
            uint32_t h = vh((uint32_t)(k * 31 + c));
            int32_t a = (int32_t)(h & 1023u) + (int32_t)(fm1_ms / (20u + (h >> 28))), rr = (int32_t)((h >> 10) % (uint32_t)(R * 6 / 10)) * (10 + bloom) / 10;
            if (rr > R - 3) rr = R - 3;
            disc(cx[k] + ((cs(a) * rr) >> 15), cy[k] + ((sn(a) * rr) >> 15), 1 + bloom / 4, SPC[(h >> 20) & 3u], 8u + (uint32_t)bloom);
        }
        if (bloom) gfx_ellipse(cx[k], cy[k], R + bloom, R + bloom, 32, 0, C_MAG, VA(bloom));
    }
    for (k = 0; k < 8; k++) {                           /* the waves: a ring of virus travelling dish to dish */
        uint32_t age = fm1_ms - lab.w[k].t0;
        int32_t f = lab.w[k].from & 3, to = lab.w[k].to & 3, p, x, y, j;
        if (age > 450u || !lab.w[k].t0) continue;
        p = (int32_t)age * 1024 / 450;
        x = cx[f] + (cx[to] - cx[f]) * p / 1024; y = cy[f] + (cy[to] - cy[f]) * p / 1024;
        for (j = 0; j < 5; j++) {                        /* the virus, and its trail of copies */
            int32_t q = p - j * 70; if (q < 0) break;
            disc(cx[f] + (cx[to] - cx[f]) * q / 1024, cy[f] + (cy[to] - cy[f]) * q / 1024, 2, j ? C_VIO : C_WHT, 12u - (uint32_t)j * 2u);
        }
        gfx_ellipse(x, y, 4 + (int32_t)(age / 60u), 4 + (int32_t)(age / 60u), 12, 0, C_MAG, VA(10 - (int32_t)(age / 50u)));
    }
    (void)lvl;
}

/* the chemistry */
static void art_acid(const rect_t *r, uint32_t t, int32_t lvl)      /* DRIVE: bubbles rising in an acid bath */
{
    int32_t k, n = 6 + ab.p[P_DRIVE] / 4, hh = r->h;
    for (k = 0; k < n; k++) {
        uint32_t h = vh((uint32_t)k * 7919u);
        int32_t sp = 1 + (int32_t)(h % 4u), y = r->y + hh - (int32_t)((t / 16u * (uint32_t)sp + (h >> 8)) % (uint32_t)hh);
        int32_t x = r->x + (int32_t)((h >> 4) % (uint32_t)r->w) + ((sn((int32_t)(t / 8u) + k * 90) * 3) >> 15), rad = 1 + (int32_t)((h >> 16) % 4u) + lvl / 80;
        gfx_ellipse(x, y, rad, rad, 10, 0, (h >> 30) ? C_MAG : C_CYN, VA(12));
    }
    art_drive(r, t, lvl);
}
static void art_spores(const rect_t *r, uint32_t t, int32_t lvl)    /* DELAY: spores copying themselves down a trail */
{
    int32_t k, fb = ab.p[P_FB1], gens = 2 + fb / 15, cx = r->x + r->w / 2, cy = r->y + r->h / 2;
    for (k = 0; k < gens; k++) {
        int32_t a = (int32_t)(t / 6u) + k * (100 + ab.p[P_T1] / 2), rr = 8 + k * (r->w / 2 - 12) / gens, j;
        for (j = 0; j < 1 + k; j++) {
            int32_t b = a + j * 1024 / (1 + k);
            disc(cx + ((cs(b) * rr) >> 15), cy + ((sn(b) * rr) >> 15), 2 + (lvl > 120), SPC[k & 3], (uint32_t)(14 - k > 3 ? 14 - k : 3));
        }
    }
}
static void art_agar(const rect_t *r, uint32_t t, int32_t lvl)      /* REVERB: the gel rippling */
{
    int32_t x, k, size = ab.p[P_RSIZE];
    for (k = 0; k < 6; k++)
        for (x = r->x; x < r->x + r->w; x += 3) {
            int32_t y = r->y + r->h * (k + 1) / 7 + ((sn(x * (4 + size / 30) + (int32_t)(t / 5u) + k * 150) * (2 + lvl / 40)) >> 15);
            vpix(x, y, k & 1 ? C_CYN : C_VIO, 9);
        }
    art_rings(r, t, lvl, ab.p[P_RSIZE], ab.p[P_RSHIM], C_CYN, C_MAG);
}
static void art_radiation(const rect_t *r, uint32_t t, int32_t lvl, uint32_t wave, uint32_t ph, int32_t depth, uint32_t seed)
{                                                    /* LFOs: a trefoil pulsing with the LFO, particle tracks */
    int32_t cx = r->x + r->w / 2, cy = r->y + r->h / 2, v = lfo_at(wave, ph >> 22, seed), R = 10 + depth / 6 + ((v * (8 + depth / 10)) >> 16), k, a;
    for (k = 0; k < 3; k++)                            /* the three blades */
        for (a = -70; a <= 70; a += 10) {
            int32_t b = k * 341 + a + (int32_t)(t / 20u);
            vline(cx + ((cs(b) * 6) >> 15), cy + ((sn(b) * 6) >> 15), cx + ((cs(b) * R) >> 15), cy + ((sn(b) * R) >> 15), C_MAG, 10);
        }
    disc(cx, cy, 3, C_WHT, 14);
    for (k = 0; k < 4 + depth / 10; k++) {            /* the tracks */
        uint32_t h = vh((uint32_t)k * 2654435761u + t / 240u);
        int32_t x0 = r->x + (int32_t)(h % (uint32_t)r->w), y0 = r->y + (int32_t)((h >> 12) % (uint32_t)r->h), ang = (int32_t)(h >> 22), len = 6 + lvl / 12;
        vline(x0, y0, x0 + ((cs(ang) * len) >> 15), y0 + ((sn(ang) * len) >> 15), (h >> 31) ? C_WHT : C_CYN, 7);
    }
    art_ribbons(r, t, wave, ph, depth, seed);
}

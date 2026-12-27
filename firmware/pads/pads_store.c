/* ROCKET PADS: the flash. The samples' table at 0x97000 (one sector) and their blocks from 0x98000 to 0xE0000
 * (288 KiB: about 35 s at 16 kHz); the pads' settings, the song and the 16 patterns in two copies at 0xE8000 and
 * 0xEC000 (four sectors each, 3840 bytes of each sector: the update loader's 0xF00 left alone), the newer one wins.
 * The phone (FM1 Pocket, Семплер) writes the samples over USB in the framing of the installer (ota.c), commands 0x70..
 * At the first start (no table) a kit of 16 sounds is made and written as bank A. (Included after audio_quiet.) */

#define SM_TAB 0x00097000u
#define SM_DATA 0x00098000u
#define SM_END 0x000E0000u
#define SM_MAGIC 0x31445052u                       /* "RPD1" */
typedef struct { uint32_t off, n; uint16_t rate; uint8_t mode, vol; char name[12]; } sm_ent_t;   /* 24 bytes */
typedef struct { uint32_t magic, count, size, crc; sm_ent_t e[PD_N]; } sm_tab_t;               /* 1552 bytes */
#define ST_A 0x000E8000u
#define ST_B 0x000EC000u
#define ST_MAGIC 0x31535052u                       /* "RPS1" */
#define ST_PER 3840u
typedef struct { uint32_t magic, seq, size, crc; pad_t pd[PD_N]; song_t sg; pat_t pt[PT_N]; } st_blob_t;

static sm_tab_t tab_ram;                           /* the table as loaded (names; the next free place) */
static st_blob_t blob;
static uint32_t st_seq, st_at;
static char pad_names[PD_N][12];

static uint32_t crc32b(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu, i, k;
    for (i = 0; i < n; i++) { c ^= p[i]; for (k = 0; k < 8u; k++) c = c & 1u ? 0xEDB88320u ^ (c >> 1) : c >> 1; }
    return ~c;
}
static const char *pad_name(uint32_t p) { return pad_names[p][0] ? pad_names[p] : "PAD"; }
static uint32_t sm_blocks(uint32_t n) { return (n + SM_BLK - 1u) / SM_BLK; }
/* an entry's mode byte: bits 0-1 the play mode, bits 6-7 the form (SF_*): its bytes */
static uint32_t sm_bytes(const sm_ent_t *e)
{
    uint32_t f = (uint32_t)e->mode >> 6;
    return f == SF_ULAW ? e->n : f == SF_PCM16 ? e->n * 2u : sm_blocks(e->n) * SM_BLKB;
}
static void xip_copy(void *d, uint32_t off, uint32_t n) { const uint8_t *s = fm1_xip_ptr(off); uint8_t *o = d; while (n--) *o++ = *s++; }

/* an erase with the sound faded out first */
static int st_erase(uint32_t off)
{
    uint32_t took, f;
    int rc;
    f = irq_save();
    audio_silence();
    rc = FL_FAR(fl_erase4k_ram)(off, &took);
    irq_restore(f);
    fm1_wdt_feed();
    return rc;
}

/* the table from the flash: each pad pointed at its blocks (none: silent) */
static void tab_load(void)
{
    uint32_t k;
    xip_copy(&tab_ram, SM_TAB, sizeof tab_ram);
    if (tab_ram.magic != SM_MAGIC || tab_ram.crc != crc32b((const uint8_t *)tab_ram.e, sizeof tab_ram.e)) {
        for (k = 0; k < PD_N; k++) tab_ram.e[k].n = 0;
        tab_ram.magic = 0;
    }
    for (k = 0; k < PD_N; k++) {
        const sm_ent_t *e = &tab_ram.e[k];
        uint32_t i;
        if (e->n >= 64u && e->rate >= 4000u && e->rate <= 48000u && e->off < SM_END - SM_DATA &&
            ((uint32_t)e->mode >> 6) != SF_PCM16 && sm_bytes(e) <= SM_END - SM_DATA - e->off) {
            sm_src[k] = fm1_xip_ptr(SM_DATA + e->off);
            sm_fmt[k] = (uint8_t)((uint32_t)e->mode >> 6);
            sm_len[k] = e->n;
            sm_rate[k] = e->rate;
            for (i = 0; i < 11u; i++) pad_names[k][i] = e->name[i] >= 32 && e->name[i] < 127 ? e->name[i] : 0;
            pad_names[k][11] = 0;
        } else {
            sm_src[k] = 0;
            sm_len[k] = 0;
            pad_names[k][0] = 0;
        }
    }
}
static uint32_t tab_free_at(void)                  /* the first byte after every sample's blocks */
{
    uint32_t k, end = 0;
    for (k = 0; k < PD_N; k++)
        if (tab_ram.e[k].n) {                      /* (a pad being replaced by a resampled sound keeps its old room) */
            uint32_t e = tab_ram.e[k].off + sm_bytes(&tab_ram.e[k]);
            if (e > end) end = e;
        }
    return (end + 3u) & ~3u;
}
static int tab_write(void)                         /* the table (tab_ram) into its sector */
{
    int rc;
    tab_ram.magic = SM_MAGIC;
    tab_ram.size = tab_free_at();
    tab_ram.crc = crc32b((const uint8_t *)tab_ram.e, sizeof tab_ram.e);
    audio_quiet();
    rc = st_erase(SM_TAB);
    if (!rc) rc = fl_write(SM_TAB, (const uint8_t *)&tab_ram, sizeof tab_ram);
    audio_resume();
    return rc;
}
static void pad_defaults(uint32_t k)
{
    pad_t *p = &pd[k];
    p->pitch = 0; p->fine = 0; p->vol = tab_ram.e[k].vol ? tab_ram.e[k].vol : 85; p->pan = 50;
    p->start = 0; p->end = 1000; p->atk = 0; p->rel = 20;
    p->mode = (tab_ram.e[k].mode & 3u) < M_COUNT ? tab_ram.e[k].mode & 3u : M_ONESHOT; p->rev = 0; p->choke = 0; p->cut = 100;
}

/* ---- the first start: the built-in kit as bank A ---- */
static void kit_create(void)
{
    int16_t *pcm = fx_cap;                         /* (scratch: nothing plays yet) */
    uint32_t k, off = 0;
    gfx_fill(0, 0, W, H, C_BG);
    gfx_text(MX, 90, &F_LABEL, "ROCKET PADS", C_DIM);
    gfx_text(MX, 110, &F_MID, "MAKING SOUNDS", C_INK);
    gfx_flush_rows(0, 240);
    for (k = 0; k < (SM_DATA - SM_TAB) / 4096u + 16u; k++)   /* the table and enough for the kit */
        if (st_erase(SM_TAB + k * 4096u)) return;
    for (k = 0; k < PD_N; k++) { tab_ram.e[k].n = 0; tab_ram.e[k].off = 0; }
    for (k = 0; k < 16u; k++) {
        uint32_t n = kit_make(k, pcm, CAP_N), nb = n, i;          /* (8-bit mu-law: cleaner than ADPCM) */
        for (i = 0; i < n; i++) rsm_buf[i] = ulaw_enc(pcm[i]);
        if (fl_write(SM_DATA + off, rsm_buf, n)) return;
        tab_ram.e[k].off = off;
        tab_ram.e[k].n = n;
        tab_ram.e[k].rate = 16000;
        tab_ram.e[k].mode = (uint8_t)(((k == 11u || k == 12u || k == 15u) ? M_GATE : M_ONESHOT) | SF_ULAW << 6);
        tab_ram.e[k].vol = 85;
        for (i = 0; i < 12u; i++) tab_ram.e[k].name[i] = 0;
        for (i = 0; KIT_NAME[k][i] && i < 11u; i++) tab_ram.e[k].name[i] = KIT_NAME[k][i];
        off = (off + nb + 3u) & ~3u;
        fm1_wdt_feed();
    }
    tab_ram.magic = SM_MAGIC;
    tab_ram.size = off;
    tab_ram.crc = crc32b((const uint8_t *)tab_ram.e, sizeof tab_ram.e);
    (void)fl_write(SM_TAB, (const uint8_t *)&tab_ram, sizeof tab_ram);
}

/* ---- the pads, the song, the patterns ---- */
static int blob_ok(uint32_t at, uint32_t *seq)
{
    uint32_t i;
    uint8_t *d = (uint8_t *)&blob;
    for (i = 0; i < sizeof blob; i += ST_PER) {
        uint32_t n = sizeof blob - i < ST_PER ? sizeof blob - i : ST_PER;
        xip_copy(d + i, at + (i / ST_PER) * 4096u, n);
    }
    if (blob.magic != ST_MAGIC || blob.size != sizeof blob ||
        blob.crc != crc32b((const uint8_t *)&blob.pd, sizeof blob - 16u))
        return 0;
    *seq = blob.seq;
    return 1;
}
static void st_load(void)
{
    uint32_t sa = 0, sb = 0, k;
    int a = blob_ok(ST_A, &sa), b = blob_ok(ST_B, &sb);
    if (a && (!b || (int32_t)(sa - sb) > 0)) { (void)blob_ok(ST_A, &sa); st_at = ST_A; st_seq = sa; }
    else if (b) { (void)blob_ok(ST_B, &sb); st_at = ST_B; st_seq = sb; }
    else {                                         /* nothing kept yet: the pads as the table says, a beat in pattern 1 */
        for (k = 0; k < PD_N; k++) pad_defaults(k);
        for (k = 0; k < PT_N; k++) { pt[k].n = 0; pt[k].bars = 1; }
        {
            static const uint8_t BEAT[16][4] = {{0, 1, 0, 0}, {0, 0, 1, 1}, {0, 0, 0, 0}, {0, 0, 1, 1}, {1, 0, 0, 0}, {0, 0, 1, 1},
                                                {0, 0, 0, 0}, {0, 0, 1, 1}, {0, 1, 0, 0}, {0, 0, 1, 1}, {0, 0, 0, 0}, {0, 0, 1, 1},
                                                {1, 0, 0, 0}, {0, 0, 1, 1}, {0, 0, 0, 1}, {0, 0, 1, 1}};   /* snare kick hat bass */
            static const uint8_t PAD4[4] = {1, 0, 3, 11};
            uint32_t s, v;
            for (s = 0; s < 16u; s++)
                for (v = 0; v < 4u; v++)
                    if ((v == 1u && s % 4u == 0u) || (v != 1u && BEAT[s][v])) {
                        ev_t *e = &pt[0].e[pt[0].n++];
                        e->tick = (uint16_t)(s * TP16); e->len = TP16 - 4u; e->pad = PAD4[v]; e->vel = v == 2u ? 80 : 110;
                    }
        }
        sg.bpm = 140; sg.swing = 0; sg.quant = 1; sg.metro = 0; sg.scale = 2; sg.root = 12; sg.chain = 0; sg.keys = 0;
        for (k = 0; k < FX_COUNT; k++) { sg.fxa[k] = 50; sg.fxb[k] = 50; }
        sg.fxon = 0; sg.master_cut = 64;
        st_at = 0;
        return;
    }
    for (k = 0; k < PD_N; k++) pd[k] = blob.pd[k];
    sg = blob.sg;
    for (k = 0; k < PT_N; k++) pt[k] = blob.pt[k];
    if (sg.bpm < 60u || sg.bpm > 220u) sg.bpm = 120;
    sg.master_cut = 64;
}
static int st_save(void)
{
    uint32_t at = st_at == ST_A ? ST_B : ST_A, i, k;
    int rc = 0;
    for (k = 0; k < PD_N; k++) blob.pd[k] = pd[k];
    blob.sg = sg;
    for (k = 0; k < PT_N; k++) blob.pt[k] = pt[k];
    blob.magic = ST_MAGIC;
    blob.seq = st_seq + 1u;
    blob.size = sizeof blob;
    blob.crc = crc32b((const uint8_t *)&blob.pd, sizeof blob - 16u);
    audio_quiet();
    for (i = 0; !rc && i < sizeof blob; i += ST_PER) {
        uint32_t n = sizeof blob - i < ST_PER ? sizeof blob - i : ST_PER, s = at + (i / ST_PER) * 4096u;
        rc = st_erase(s);
        if (!rc) rc = fl_write(s, (const uint8_t *)&blob + i, n);
    }
    audio_resume();
    if (!rc) { st_at = at; st_seq++; }
    return rc;
}

/* ---- resampling: the recording into the pad chosen (RAM until SAVE) ---- */
static void rs_finish(void)
{
    uint32_t p = ui.sel;
    rsm.on = 0;
    if (rsm.nblk < 2u) { say("TOO SHORT"); return; }
    if (ui.ram_pad >= 0 && (uint32_t)ui.ram_pad != p) {   /* the last one not kept: its pad as it was */
        sm_src[ui.ram_pad] = ui.ram_old_src; sm_len[ui.ram_pad] = ui.ram_old_len; sm_rate[ui.ram_pad] = ui.ram_old_rate;
        sm_fmt[ui.ram_pad] = (uint8_t)((uint32_t)tab_ram.e[ui.ram_pad].mode >> 6);
    }
    if ((uint32_t)ui.ram_pad != p) { ui.ram_old_src = sm_src[p]; ui.ram_old_len = sm_len[p]; ui.ram_old_rate = sm_rate[p]; }
    voices_all_off();
    sm_src[p] = rsm_buf;
    sm_len[p] = rsm.nblk * SM_BLK;
    sm_rate[p] = 16000;
    sm_fmt[p] = SF_ADPCM;
    pd[p].start = 0; pd[p].end = 1000; pd[p].pitch = 0; pd[p].fine = 0; pd[p].rev = 0; pd[p].mode = M_ONESHOT; pd[p].vol = 90; pd[p].cut = 100;
    pad_names[p][0] = 'R'; pad_names[p][1] = 'E'; pad_names[p][2] = 'S'; pad_names[p][3] = (char)('A' + p / 16u);
    put_u(&pad_names[p][4], p % 16u + 1u);
    ui.ram_pad = (int16_t)p;
    say("SAVE TO KEEP");
}
static int pads_save(void)
{
    int rc;
    if (ui.ram_pad >= 0) {                         /* the resampled sound into the flash first */
        uint32_t p = (uint32_t)ui.ram_pad, at = tab_free_at(), nb = sm_blocks(sm_len[p]), b;
        if (SM_DATA + at + nb * SM_BLKB > SM_END) { say("MEMORY FULL"); return -1; }
        audio_quiet();
        rc = 0;
        for (b = (SM_DATA + at + 4095u) & ~4095u; !rc && b < SM_DATA + at + nb * SM_BLKB; b += 4096u)
            rc = st_erase(b);                      /* (sectors past the last sample hold nothing: erased fresh) */
        /* (the sector it starts in, if not at its start, holds the last sample's tail; past it, still erased) */
        if (!rc) rc = fl_write(SM_DATA + at, rsm_buf, nb * SM_BLKB);
        audio_resume();
        if (rc) return rc;
        tab_ram.e[p].off = at;
        tab_ram.e[p].n = sm_len[p];
        tab_ram.e[p].rate = 16000;
        tab_ram.e[p].mode = M_ONESHOT | SF_ADPCM << 6;
        tab_ram.e[p].vol = 90;
        for (b = 0; b < 12u; b++) tab_ram.e[p].name[b] = pad_names[p][b];
        ui.ram_pad = -1;
        if (tab_write()) return -1;
        sm_src[p] = fm1_xip_ptr(SM_DATA + at);
    }
    return st_save();
}

static int store_erase_all(void)                   /* SAVE held at power-on: everything (the kit made again) */
{
    int rc;
    audio_quiet();
    rc = st_erase(ST_A) | st_erase(ST_B) | st_erase(SM_TAB);
    audio_resume();
    tab_load();
    kit_create();
    tab_load();
    st_load();
    return rc;
}

static void pads_boot(void)
{
    fl_plain_window_init();                        /* the data area readable as it is written (not decrypted) */
    tab_load();
    if (!tab_ram.magic) { kit_create(); tab_load(); }
    st_load();
    pd_st.pat = pd_st.pat_next = 0;
}

/* ---- the phone's commands (the installer's framing: ota_dec[2] the command, the body from ota_dec + 6) ---- */
static uint8_t sx_msg[8 + 4 + 600], sx_wire[2 + 700];
static int sx_reply(uint32_t cmd, uint32_t code, const uint8_t *body, uint32_t n)
{
    uint32_t i, s = 0, w;
    sx_msg[0] = 0; sx_msg[1] = 0x59; sx_msg[2] = (uint8_t)cmd;
    sx_msg[3] = (uint8_t)(n + 1u); sx_msg[4] = (uint8_t)((n + 1u) >> 8); sx_msg[5] = 0;   /* (n <= 600) */
    sx_msg[6] = (uint8_t)code; s = code;
    for (i = 0; i < n; i++) { sx_msg[7 + i] = body[i]; s += body[i]; }
    sx_msg[7 + n] = (uint8_t)~s;
    sx_wire[0] = 0xF0;
    w = 1u + ota_pack7(sx_msg, 8u + n, sx_wire + 1);
    sx_wire[w++] = 0xF7;
    return ota_wire_send(sx_wire, w);
}
static struct { uint32_t size; uint8_t erased[(SM_END - SM_TAB) / 4096u]; uint8_t on; } up;
static void pads_sysex(uint32_t d)
{
    uint32_t cmd = ota_dec[2], len = d - 7u, k;
    const uint8_t *b = ota_dec + 6;
    uint8_t r[16];
    if (cmd < 0x70u || cmd > 0x7Au) return;
    /* the phone's mirror: 0x75 PATTERN {k} -> {k, bars, n, events (6 bytes)}; 0x76 PATTERN SET {k, bars, first, total,
     * events}; 0x77 PADS {half} -> 32 pads' settings (16 bytes each); 0x78 PADS SET {first, count, settings};
     * 0x79 SONG -> the song's settings; 0x7A SONG SET {settings} */
    if (cmd == 0x75u) {
        static uint8_t q[4 + PT_EV * 6u];
        uint32_t kk = len ? b[0] % PT_N : 0u, i;
        const pat_t *pp = &pt[kk];
        q[0] = (uint8_t)kk; q[1] = pp->bars; q[2] = pp->n; q[3] = 0;
        for (i = 0; i < pp->n; i++) {
            uint8_t *e = q + 4 + i * 6u;
            e[0] = (uint8_t)pp->e[i].tick; e[1] = (uint8_t)(pp->e[i].tick >> 8); e[2] = (uint8_t)pp->e[i].len; e[3] = (uint8_t)(pp->e[i].len >> 8);
            e[4] = pp->e[i].pad; e[5] = (uint8_t)(pp->e[i].vel & 0x7Fu);
        }
        sx_reply(cmd, 0, q, 4u + pp->n * 6u);
        return;
    }
    if (cmd == 0x76u) {
        uint32_t kk, first, total, cnt, i, f;
        if (len < 4u) { sx_reply(cmd, 2, 0, 0); return; }
        kk = b[0] % PT_N; first = b[2]; total = b[3]; cnt = (len - 4u) / 6u;
        if (total > PT_EV || first + cnt > PT_EV) { sx_reply(cmd, 2, 0, 0); return; }
        f = irq_save();
        pt[kk].bars = (uint8_t)(b[1] == 2u || b[1] == 4u ? b[1] : 1u);
        for (i = 0; i < cnt; i++) {
            const uint8_t *e = b + 4 + i * 6u;
            ev_t *d = &pt[kk].e[first + i];
            d->tick = (uint16_t)(e[0] | e[1] << 8); d->len = (uint16_t)(e[2] | e[3] << 8); d->pad = (uint8_t)(e[4] % PD_N); d->vel = (uint8_t)(e[5] & 0x7Fu);
            if (d->tick >= pat_ticks(kk)) d->tick = (uint16_t)(d->tick % pat_ticks(kk));
        }
        pt[kk].n = (uint8_t)total;
        irq_restore(f);
        sx_reply(cmd, 0, 0, 0);
        return;
    }
    if (cmd == 0x77u) {
        uint32_t h = len ? b[0] & 1u : 0u;
        sx_reply(cmd, 0, (const uint8_t *)&pd[h * 32u], 32u * sizeof(pad_t));
        return;
    }
    if (cmd == 0x78u) {
        uint32_t first = len >= 2u ? b[0] : 0u, cnt = len >= 2u ? b[1] : 0u, i;
        if (first + cnt > PD_N || len < 2u + cnt * sizeof(pad_t)) { sx_reply(cmd, 2, 0, 0); return; }
        for (i = 0; i < cnt * sizeof(pad_t); i++) ((uint8_t *)&pd[first])[i] = b[2 + i];
        for (i = first; i < first + cnt; i++) { if (pd[i].end > 1000u) pd[i].end = 1000; if (pd[i].start >= pd[i].end) pd[i].start = 0; if (pd[i].mode >= M_COUNT) pd[i].mode = 0; }
        sx_reply(cmd, 0, 0, 0);
        return;
    }
    if (cmd == 0x79u) { sx_reply(cmd, 0, (const uint8_t *)&sg, sizeof sg); return; }
    if (cmd == 0x7Au) {
        if (len < sizeof sg) { sx_reply(cmd, 2, 0, 0); return; }
        for (k = 0; k < sizeof sg; k++) ((uint8_t *)&sg)[k] = b[k];
        if (sg.bpm < 60u || sg.bpm > 220u) sg.bpm = 120;
        sx_reply(cmd, 0, 0, 0);
        return;
    }
    if (cmd == 0x70u) {                            /* INFO: version, playing, pads used, free and whole room */
        uint32_t used = 0, fr = SM_END - SM_DATA - tab_free_at(), cap = SM_END - SM_DATA;
        for (k = 0; k < PD_N; k++) used += sm_src[k] != 0;
        r[0] = 1; r[1] = pd_st.playing; r[2] = (uint8_t)used; r[3] = 0;
        ota_wr32(r + 4, fr); ota_wr32(r + 8, cap);
        sx_reply(cmd, 0, r, 12);
        return;
    }
    if (cmd == 0x74u) {                            /* READ {offset, count <= 256} -> {offset, the bytes} */
        static uint8_t q[4 + 256];
        uint32_t off = len >= 8u ? ota_rd32(b) : 0xFFFFFFFFu, n = len >= 8u ? ota_rd32(b + 4) : 0u;
        if (n > 256u || off > SM_END - SM_TAB || n > SM_END - SM_TAB - off) { sx_reply(cmd, 2, 0, 0); return; }
        ota_wr32(q, off);
        xip_copy(q + 4, SM_TAB + off, n);
        sx_reply(cmd, 0, q, 4u + n);
        return;
    }
    if (pd_st.playing || rsm.on) { say("STOP TO LOAD"); sx_reply(cmd, 1, 0, 0); return; }
    if (cmd == 0x71u) {                            /* BEGIN {size}: the table erased, the pads silent */
        uint32_t size = len >= 4u ? ota_rd32(b) : 0u;
        if (size < 16u + sizeof(sm_ent_t) || size > SM_END - SM_TAB) { sx_reply(cmd, 2, 0, 0); return; }
        voices_all_off();
        for (k = 0; k < PD_N; k++) sm_src[k] = 0;
        ui.ram_pad = -1;
        for (k = 0; k < sizeof up.erased; k++) up.erased[k] = 0;
        up.size = size;
        up.on = 1;
        audio_quiet();
        k = (uint32_t)st_erase(SM_TAB);
        audio_resume();
        up.erased[0] = 1;
        say("LOADING SOUNDS");
        sx_reply(cmd, k ? 3u : 0u, 0, 0);
        return;
    }
    if (cmd == 0x72u) {                            /* DATA {offset, bytes}: each sector erased as it is first reached */
        uint32_t off = len >= 4u ? ota_rd32(b) : 0u, n = len >= 4u ? len - 4u : 0u, s;
        int rc = 0;
        if (!up.on || off < 16u || n > 512u || off > up.size || n > up.size - off) { sx_reply(cmd, 2, 0, 0); return; }
        for (s = off / 4096u; !rc && s <= (off + n - 1u) / 4096u; s++)
            if (!up.erased[s]) { up.erased[s] = 1; rc = st_erase(SM_TAB + s * 4096u); }
        if (!rc) rc = fl_write(SM_TAB + off, b + 4, n);
        sx_reply(cmd, rc ? 3u : 0u, 0, 0);
        return;
    }
    if (cmd == 0x73u) {                            /* COMMIT {the table's first 16 bytes}: written last, then checked */
        int rc;
        if (!up.on || len < 16u) { sx_reply(cmd, 2, 0, 0); return; }
        rc = fl_write(SM_TAB, b, 16u);
        up.on = 0;
        tab_load();
        if (rc || !tab_ram.magic) { say("SOUNDS DON'T CHECK"); sx_reply(cmd, rc ? 3u : 4u, 0, 0); return; }
        for (k = 0; k < PD_N; k++) pad_defaults(k);
        say("SOUNDS LOADED");
        sx_reply(cmd, 0, 0, 0);
    }
}

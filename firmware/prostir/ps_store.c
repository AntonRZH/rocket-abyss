/* ROCKET PROSTIR: the flash. Eight USER scenes and the scene last played, in one sector at 0xE8000 (3840 bytes of it:
 * the update loader's 0xF00.. left alone), with a check. SAVE puts the scene playing into its USER slot (a factory
 * scene: into the first free one). (Included after audio_quiet.) */
#define PS_SECT 0x000E8000u
#define PS_MAGIC 0x32535052u                       /* "RPS2": scenes with their effects */
typedef struct { uint32_t magic, crc; uint8_t last, has[PS_USER], rsv[3]; scene_t s[PS_USER]; } ps_blob_t;
static ps_blob_t ps_blob;
typedef char ps_blob_fits[sizeof(ps_blob_t) <= 3840u ? 1 : -1];

static uint32_t ps_crc(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu, i, k;
    for (i = 0; i < n; i++) { c ^= p[i]; for (k = 0; k < 8u; k++) c = c & 1u ? 0xEDB88320u ^ (c >> 1) : c >> 1; }
    return ~c;
}
static int ps_write(void)
{
    uint32_t took, f;
    int rc;
    ps_blob.magic = PS_MAGIC;
    ps_blob.crc = ps_crc((const uint8_t *)&ps_blob.last, sizeof ps_blob - 8u);
    audio_quiet();
    f = irq_save();
    audio_silence();
    rc = FL_FAR(fl_erase4k_ram)(PS_SECT, &took);
    irq_restore(f);
    fm1_wdt_feed();
    if (!rc) rc = fl_write(PS_SECT, (const uint8_t *)&ps_blob, sizeof ps_blob);
    audio_resume();
    return rc;
}
static int scene_save(void)
{
    uint32_t slot = ui.cur >= PS_NFACTORY ? ui.cur - PS_NFACTORY : PS_USER, i;
    if (slot >= PS_USER) { for (i = 0; i < PS_USER; i++) if (!user_has[i]) { slot = i; break; } }
    if (slot >= PS_USER) slot = 0;
    if (ui.cur < PS_NFACTORY) {                    /* a factory scene saved: named after it, in the slot */
        char *q = sc.name; uint32_t n = 0;
        while (q[n] && n < 8u) n++;
        q[n] = '+'; q[n + 1u < 12u ? n + 1u : 11u] = 0;
    }
    user_sc[slot] = sc;
    user_has[slot] = 1;
    for (i = 0; i < PS_USER; i++) { ps_blob.s[i] = user_sc[i]; ps_blob.has[i] = user_has[i]; }
    ps_blob.last = (uint8_t)(PS_NFACTORY + slot);
    ui.cur = (uint8_t)(PS_NFACTORY + slot);
    ui.edited = 0;
    return ps_write();
}
static int store_erase_all(void)                   /* SAVE held at power-on: the USER scenes gone */
{
    uint32_t took, f, i;
    int rc;
    audio_quiet();
    f = irq_save();
    audio_silence();
    rc = FL_FAR(fl_erase4k_ram)(PS_SECT, &took);
    irq_restore(f);
    audio_resume();
    for (i = 0; i < PS_USER; i++) user_has[i] = 0;
    scene_load(0);
    return rc;
}
static void prostir_boot(void)
{
    const ps_blob_t *b = (const ps_blob_t *)fm1_xip_ptr(PS_SECT);
    uint32_t i;
    fl_plain_window_init();
    for (i = 0; i < sizeof ps_blob; i++) ((uint8_t *)&ps_blob)[i] = ((const uint8_t *)b)[i];
    if (ps_blob.magic == PS_MAGIC && ps_blob.crc == ps_crc((const uint8_t *)&ps_blob.last, sizeof ps_blob - 8u)) {
        for (i = 0; i < PS_USER; i++) { user_sc[i] = ps_blob.s[i]; user_has[i] = ps_blob.has[i]; }
        scene_load(ps_blob.last < scene_count() ? ps_blob.last : 0u);
    } else {
        for (i = 0; i < sizeof ps_blob; i++) ((uint8_t *)&ps_blob)[i] = 0;
        scene_load(0);
    }
}

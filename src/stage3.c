/*
 * MEGA#Markdown v1.05 - resident Stage 3 helpers: themes, overlays,
 * preferences defaults, SID sounds, RTC, autosave and crash recovery.
 * Copyright (c) 2027 retroCombs Media, LLC. MIT License (see LICENSE).
 */
#include "mm.h"

uint8_t th_bg = 6, th_text = 1, th_status = 15, th_head = 13, th_menu = 14;
prefs_t prefs = {PREFS_MAGIC, 0, 0, 0, 1, 5, 1, 1, 1, 1, 1, 1, 1, 1, 0}; /* v1.01: sounds on; v1.02: line numbers off */
char cur_name[17] = FILE_NAME;
uint8_t cur_dev = 0, as_flag = 0;

HI_CODE
/* bg, text, status, head, menu for each theme:
 * 0 Classic MEGA65 Blue, 1 Dark Charcoal, 2 Retro Amber, 3 Retro Green */
static const uint8_t themes[NTHEMES][5] = {
    {6, 1, 15, 13, 14}, {0, 15, 12, 1, 11}, {0, 8, 7, 7, 8}, {0, 5, 13, 13, 5}};

void apply_theme(uint8_t t)
{
    const uint8_t *c = themes[t < NTHEMES ? t : 0];
    th_bg = c[0]; th_text = c[1]; th_status = c[2]; th_head = c[3]; th_menu = c[4];
    POKE(0xD020, th_bg);
    POKE(0xD021, th_bg);
}

/* ---- Overlays ------------------------------------------------------------ */
/* Offsets in the store image and sizes (absolute symbols, ld/link.ld). */
extern char __ovp_off[], __ovp_size[], __ovu_off[], __ovu_size[], __ovx_off[], __ovx_size[],
    __ovm_off[], __ovm_size[], __ovd_off[], __ovd_size[];
static uint8_t ovl_cur = 0xFF;
void ovl_load(uint8_t id)
{
    static char *const off[5] = {__ovp_off, __ovu_off, __ovx_off, __ovm_off, __ovd_off};
    static char *const size[5] = {__ovp_size, __ovu_size, __ovx_size, __ovm_size, __ovd_size};
    if (id == ovl_cur) return;
    lcopy(STORE_OFF(off[id]), OV_VMA, (uint16_t)size[id]);
    ovl_cur = id;
}

/* The drop-down menus run in the menu overlay (v1.03). */
uint8_t menu_run(uint8_t m, uint8_t by_mouse)
{
    ovl_load(OV_M);
    return menu_ov(m, by_mouse);
}

void format_cmd(uint8_t c)
{
    ovl_load(OV_M);
    format_ov(c);
}

/* Preview; P / CTRL+P there opens the Preferences window over it (the
 * UI overlay replaces the preview code, so preview_ov returns, Prefs runs,
 * and the preview resumes at the same place). */
void preview(void)
{
    uint8_t r = 0;
    for (;;) {
        apply_theme(prefs.ptheme);
        ovl_load(OV_PREVIEW);
        if (!preview_ov(r)) break;
        r = 1;
        ovl_load(OV_UI);
        prefs_ov(1);
    }
    /* ESC leaves the preview overlay. Put the editor VIC-IV state back
     * before redrawing: on real hardware a stale MAP or screen pointer
     * leaves the preview's blue page on screen, and a leftover ESC would
     * be read by the editor as Quit. */
    map_clear();
    set_mode(cols);
    editor_vic_fix();
    apply_theme(prefs.theme);
    editor_refresh();
    flush_keys();
}

/* MEGA+cursor keys: the code is in the menu/Format overlay (v1.03). */
__attribute__((noinline)) void ctrl_move(uint8_t k, uint8_t back)
{
    ovl_load(OV_M);
    ctrl_move_ov(k, back);
}


static uint8_t finish_save_prompt(uint8_t r)
{
    if (r != 2) return r;
    /* New / unnamed document: Save has to ask for the drive and name. */
    ovl_load(OV_X);
    if (!files_ov(1)) return 0;
    save_document();
    return !dirty;
}

uint8_t ask_unsaved(void)
{
    if (!dirty) return 1;
    ovl_load(OV_UI);
    return finish_save_prompt(unsaved_ov());
}

/* MEGA+Q / File > Quit: always confirm. 1 = leave, 0 = stay. */
uint8_t ask_quit_confirm(void)
{
    ovl_load(OV_UI);
    return finish_save_prompt(quit_confirm_ov());
}

/* ---- SID (SID 1 at $D400, MEGA65 User's Guide SID appendix) --------------- */
volatile uint8_t snd_n = 0; /* sounds played (SID registers are write-only) */
void sound(uint8_t kind)
{
    static const uint8_t fhi[3] = {0x30, 0x60, 0x22};
    uint16_t i;
    if (!prefs.sound) return;
    POKE(0xD418, 0x0F);            /* volume 15 */
    POKE(0xD405, kind == 2 ? 0x09 : 0x00); /* attack/decay */
    POKE(0xD406, 0x00);            /* sustain 0 / release 0 */
    POKE(0xD400, 0);
    POKE(0xD401, fhi[kind]);
    POKE(0xD404, kind == 1 ? 0x81 : 0x11); /* noise or triangle, gate on */
    for (i = 0; i < (kind == 2 ? 6000U : 400U); i++) POKE(0xD020, PEEK(0xD020));
    POKE(0xD404, kind == 1 ? 0x80 : 0x10); /* gate off */
    snd_n++;
}

/* ---- RTC ($FFD7110-$FFD7115, BCD; iomap.txt RTC:RTCSEC..RTCYEAR) ----------- */
uint8_t rtc_bcd(uint8_t reg)
{
    uint8_t v = lpeek(0xFFD7110UL + reg);
    if (reg == 2) v &= 0x3F;       /* hours: bit 7 = 24 h mode flag */
    return v;
}

static uint16_t now_min(void)
{
    uint8_t h = rtc_bcd(2), m = rtc_bcd(1);
    return (uint16_t)(((h >> 4) * 10 + (h & 15)) * 60 + (m >> 4) * 10 + (m & 15));
}

/* ---- Autosave + crash recovery ---------------------------------------------
 * When the text is unsaved and the interval has passed, the whole text is
 * copied to Attic RAM ($8000100) with a header at $8000000. Attic RAM
 * survives a reset (not a power-off); on the next start the editor offers
 * to bring the text back. Saving, loading, New and Quit clear the header. */
static uint16_t as_last = 0xFFFF;
uint8_t as_hh, as_mm;
void autosave_tick(void)
{
    uint16_t n = now_min(), d;
    uint32_t L;
    if (as_last == 0xFFFF) as_last = n;
    if (!prefs.autosave || !dirty) { as_last = n; return; }
    d = (uint16_t)(n >= as_last ? n - as_last : n + 1440 - as_last);
    if (d < prefs.as_min) return;
    as_last = n;
    L = text_len();
    {
        /* lcopy counts are 16-bit: copy in 32 KB pieces */
        uint32_t p = 0, src, n2;
        while (p < L) {
            src = p < gs ? BUF_BASE + p : BUF_BASE + ge + (p - gs);
            n2 = (p < gs ? gs : L) - p;
            if (n2 > 0x8000) n2 = 0x8000;
            lcopy(src, RECOVER_TXT + p, (uint16_t)n2);
            p += n2;
        }
    }
    lpoke(RECOVER_HDR, 'M'); lpoke(RECOVER_HDR + 1, 'M');
    lpoke(RECOVER_HDR + 2, 'R'); lpoke(RECOVER_HDR + 3, '1');
    lcopy((uint32_t)&L, RECOVER_HDR + 4, 4);
    lpoke(RECOVER_HDR + 8, 1);
    as_flag = 1;
    as_hh = rtc_bcd(2); as_mm = rtc_bcd(1);
}

void recover_mark_clean(void)
{
    lpoke(RECOVER_HDR + 8, 0);
    as_flag = 0;
}

/*
 * MEGA#Markdown v1.05 - VIC-IV text screen, keyboard queue, small helpers.
 * Copyright (c) 2027 retroCombs Media, LLC. MIT License (see LICENSE).
 */
#include "mm.h"

uint8_t cols = 80;
uint16_t row_off[25];
char msg[48];

char *put_str(char *d, const char *s)
{
    while (*s) *d++ = *s++;
    return d;
}

/* Decimal by repeated subtraction (v1.02): no 32-bit division routine
 * in the program, which frees room in the low region. Values here stay
 * below 10,000,000 (document length, line numbers, word counts). */
char *put_u32(char *d, uint32_t v)
{
    static const uint32_t p10[6] = {1000000, 100000, 10000, 1000, 100, 10};
    uint8_t i, c, z = 0;
    for (i = 0; i < 6; i++) {
        for (c = '0'; v >= p10[i]; c++) v -= p10[i];
        if (c > '0' || z) { *d++ = (char)c; z = 1; }
    }
    *d++ = (char)('0' + (uint8_t)v);
    return d;
}

char *put_hex(char *d, uint8_t v)
{
    static const char hx[] = "0123456789ABCDEF";
    *d++ = '$';
    *d++ = hx[v >> 4];
    *d++ = hx[v & 15];
    return d;
}

void set_msg(const char *s)
{
    strncpy(msg, s, sizeof(msg) - 1);
    msg[sizeof(msg) - 1] = 0;
}

static void wait_frame(void)
{
    while (PEEK(0xD012) != 0x20) {}
    while (PEEK(0xD012) == 0x20) {}
}

void set_mode(uint8_t c)
{
    cols = c;
    { uint8_t i; uint16_t o = 0; for (i = 0; i < 25; i++) { row_off[i] = o; o += c; } }
    POKE(0xD02F, 0x47); /* VIC-IV knock */
    POKE(0xD02F, 0x53);
    POKE(0xD05D, PEEK(0xD05D) | 0x80); /* hot registers on: let the VIC-IV recalc */
    if (c == 80)
        POKE(0xD031, (PEEK(0xD031) | 0xA0) & 0xF7); /* H640 on, V400 off, ATTR on */
    else
        POKE(0xD031, (PEEK(0xD031) | 0x20) & 0x77); /* H640 off, V400 off, ATTR on */
    wait_frame();
    wait_frame();
    POKE(0xD05D, PEEK(0xD05D) & 0x7F); /* hot registers off, so our pointers stick */
    /* Text X position (TEXTXPOS, $D04C + low nibble of $D04D). 80 columns:
     * $50, as mega65-libc conio does (it compensates the VIC-III H640
     * offset). 40 columns: start exactly at the side border edge, the
     * single side border width (SDBDRWD, $D05C + bits 0-5 of $D05D) the
     * VIC-IV just set for this mode. conio's $4E started 2 pixels inside
     * the border and clipped the first column. */
    if (c == 80) {
        POKE(0xD04C, 0x50);
        POKE(0xD04D, PEEK(0xD04D) & 0xF0);
    } else {
        POKE(0xD04C, PEEK(0xD05C));
        POKE(0xD04D, (PEEK(0xD04D) & 0xF0) | (PEEK(0xD05D) & 0x0F));
    }
    POKE(0xD058, c);  /* LINESTEP */
    POKE(0xD059, 0);
    POKE(0xD05E, c);  /* CHRCOUNT */
    POKE(0xD060, 0x00); /* SCRNPTR = $0000800 */
    POKE(0xD061, 0x08);
    POKE(0xD062, 0x00);
    POKE(0xD063, 0x00);
    POKE(0xD064, 0x00); /* COLPTR = 0 (colour RAM $FF80000) */
    POKE(0xD065, 0x00);
    POKE(0xD068, (uint8_t)(FONT_ADDR & 0xFF)); /* CHARPTR = our ASCII font */
    POKE(0xD069, (uint8_t)((FONT_ADDR >> 8) & 0xFF));
    POKE(0xD06A, (uint8_t)((FONT_ADDR >> 16) & 0xFF));
    POKE(0xD020, COL_BG);
    POKE(0xD021, COL_BG);
    editor_vic_fix(); /* full 28-bit CHARPTR $D068-$D06B, including the high byte */
    lfill(COLRAM, COL_MENU, c);
    lfill(COLRAM + c, COL_TEXT, (size_t)c * TEXT_ROWS);
    lfill(COLRAM + row_off[STATUS_ROW], COL_STATUS, c);
    spr_setup();
}

/* ---- Sprites: sprite 0 = mouse pointer, 1-3 = menu highlight bar --------
 * 16-bit sprite pointers (SPRPTR16, $D06E bit 7) with the pointer list at
 * SPR_PTRS ($D06C-$D06E), so the sprite data can live in bank 5. Sprites
 * 1-3 are 64 pixels wide (SPRX64EN, $D057) and sit behind the text
 * (sprite priority $D01B), so the bar shows through around the letters.
 * Sprite X/Y origin: the text area's top-left pixel is at sprite position
 * (SPR_X0, SPR_Y0), the VIC-II values; checked in Xemu screenshots. */
#define SPR_X0 24
#define SPR_Y0 50
static uint8_t spr_en, bar_w = 0xFF;
static const uint8_t arrow[63] = {
    0xC0, 0, 0, 0xE0, 0, 0, 0xF0, 0, 0, 0xF8, 0, 0, 0xFC, 0, 0, 0xFE, 0, 0,
    0xFF, 0, 0, 0xFF, 0x80, 0, 0xFC, 0, 0, 0xDC, 0, 0, 0x8E, 0, 0, 0x0E, 0, 0,
    0x07, 0, 0, 0x07, 0, 0, 0x03, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0};

void spr_setup(void)
{
    static uint8_t ptrs[8];
    uint8_t i;
    uint16_t v;
    for (i = 0; i < 4; i++) {
        v = (uint16_t)((i ? SPR_BAR + (i - 1) * 192UL : SPR_DATA) >> 6);
        ptrs[i * 2] = (uint8_t)v;
        ptrs[i * 2 + 1] = (uint8_t)(v >> 8);
    }
    lcopy((uint32_t)ptrs, SPR_PTRS, 8);
    lcopy((uint32_t)arrow, SPR_DATA, 63);
    POKE(0xD06C, (uint8_t)SPR_PTRS);
    POKE(0xD06D, (uint8_t)(SPR_PTRS >> 8));
    POKE(0xD06E, 0x80 | (uint8_t)(SPR_PTRS >> 16));
    POKE(0xD057, 0x0E);          /* sprites 1-3: 64 pixels wide */
    POKE(0xD01B, 0x0E);          /* bar behind the text, pointer in front */
    POKE(0xD017, 0);
    POKE(0xD01D, 0);
    POKE(0xD01C, 0);
    POKE(0xD06B, 0);
    POKE(0xD055, 0);
    POKE(0xD076, 0);
    POKE(0xD054, PEEK(0xD054) & 0xEF); /* sprite H640 off: 320-pixel units */
    POKE(0xD027, 1);
    POKE(0xD028, COL_BAR);
    POKE(0xD029, COL_BAR);
    POKE(0xD02A, COL_BAR);
    bar_w = 0xFF;
    POKE(0xD015, spr_en);
}

static void spr_pos(uint8_t n, uint16_t x, uint16_t y)
{
    uint8_t b = (uint8_t)(1 << n);
    POKE(0xD000 + n * 2, (uint8_t)x);
    POKE(0xD001 + n * 2, (uint8_t)y);
    POKE(0xD010, (x & 0x100) ? (PEEK(0xD010) | b) : (PEEK(0xD010) & ~b));
}

/* Character cell width in sprite pixels. */
static uint8_t cellw(void) { return cols == 80 ? 4 : 8; }

void spr_bar(uint8_t x, uint8_t y, uint8_t w)
{
    uint8_t row[8], i, j, k;
    uint16_t pw, px, off;
    if (!w) {
        spr_en &= 0xF1;
        POKE(0xD015, spr_en);
        return;
    }
    pw = (uint16_t)w * cellw();
    if (w != bar_w) {
        bar_w = w;
        for (i = 0; i < 3; i++) {
            for (j = 0; j < 8; j++) {
                row[j] = 0;
                for (k = 0; k < 8; k++) {
                    off = (uint16_t)i * 64 + j * 8 + k;
                    if (off < pw) row[j] |= (uint8_t)(0x80 >> k);
                }
            }
            lfill(SPR_BAR + i * 192UL, 0, 168);
            for (j = 0; j < 8; j++) lcopy((uint32_t)row, SPR_BAR + i * 192UL + j * 8, 8);
        }
    }
    px = SPR_X0 + (uint16_t)x * cellw();
    for (i = 0; i < 3; i++) spr_pos((uint8_t)(i + 1), px + i * 64, SPR_Y0 + (uint16_t)y * 8);
    spr_en |= 0x0E;
    POKE(0xD015, spr_en);
}

void spr_pointer(uint16_t x, uint16_t y, uint8_t on)
{
    if (on) {
        spr_pos(0, SPR_X0 + x, SPR_Y0 + y);
        spr_en |= 1;
    } else {
        spr_en &= 0xFE;
    }
    POKE(0xD015, spr_en);
}

void video_init(void)
{
    POKE(0x00, 65); /* 40 MHz */
    uint16_t i;
    /* Glyphs 0-127 from the program, 128-255 the same shapes inverted. */
    lcopy(STORE_PHYS(font_data), FONT_ADDR, 1024);
    for (i = 0; i < 1024; i += 256) {
        uint8_t j = 0;
        lcopy(FONT_ADDR + i, (uint32_t)scratch, 256);
        do {
            scratch[j] = (uint8_t)~scratch[j];
            j++;
        } while (j);
        lcopy((uint32_t)scratch, FONT_ADDR + 1024 + i, 256);
    }
    set_mode(80);
}

void draw_text_at(uint8_t x, uint8_t y, const char *s, uint8_t inv)
{
    uint8_t *d = SCREEN + row_off[y] + x;
    while (*s && x < cols) {
        *d++ = (uint8_t)(*s++) | inv;
        x++;
    }
}

void clear_rows(uint8_t from, uint8_t to)
{
    memset(SCREEN + row_off[from], ' ', (uint16_t)(to - from) * cols);
    if (to > from) lfill(COLRAM + row_off[from], COL_TEXT, (uint16_t)(to - from) * cols);
}

void row_colour(uint8_t y, uint8_t col)
{
    lfill(COLRAM + row_off[y], col, cols);
}

/* Draw s (padded) as the inverted status bar. */
void status_line(const char *s)
{
    uint8_t i = 0, *d = SCREEN + row_off[STATUS_ROW];
    while (*s && i < cols) d[i++] = (uint8_t)*s++ | 0x80;
    while (i < cols) d[i++] = ' ' | 0x80;
}

/* ---- Keyboard (hardware typing queue $D610) ----------------------------- */
uint8_t key_mod;
uint8_t get_key(void)
{
    uint8_t k = PEEK(0xD610);
    if (k) {
        key_mod = PEEK(0xD60A);
        POKE(0xD610, 0);
    }
    return k;
}

void flush_keys(void)
{
    while (PEEK(0xD610)) POKE(0xD610, 0);
}

uint8_t wait_key(void)
{
    uint8_t k;
    while (!(k = get_key())) {}
    return k;
}

/*
 * MEGA#Markdown v1.0 - VIC-IV text screen, keyboard queue, small helpers.
 * Copyright (c) 2027 retroCombs Media, LLC. MIT License (see LICENSE).
 */
#include "mm.h"

uint8_t cols = 80;
char msg[48];

char *put_str(char *d, const char *s)
{
    while (*s) *d++ = *s++;
    return d;
}

char *put_u32(char *d, uint32_t v)
{
    char tmp[11];
    uint8_t n = 0;
    do {
        tmp[n++] = (char)('0' + (uint8_t)(v % 10));
        v /= 10;
    } while (v);
    while (n) *d++ = tmp[--n];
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
    POKE(0xD02F, 0x47); /* VIC-IV knock */
    POKE(0xD02F, 0x53);
    POKE(0xD05D, PEEK(0xD05D) | 0x80); /* hot registers on: let the VIC-IV recalc */
    if (c == 80)
        POKE(0xD031, (PEEK(0xD031) | 0x80) & 0xF7); /* H640 on, V400 off */
    else
        POKE(0xD031, PEEK(0xD031) & 0x77); /* H640 off, V400 off */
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
    lfill(COLRAM, COL_TEXT, (size_t)c * TEXT_ROWS);
    lfill(COLRAM + (uint32_t)c * TEXT_ROWS, COL_STATUS, c);
}

void video_init(void)
{
    POKE(0x00, 65); /* 40 MHz */
    uint16_t i;
    /* Glyphs 0-127 from the program, 128-255 the same shapes inverted. */
    lcopy((uint32_t)font_data, FONT_ADDR, 1024);
    for (i = 0; i < 1024; i += 256) {
        uint8_t j = 0;
        do {
            scratch[j] = (uint8_t)~font_data[i + j];
            j++;
        } while (j);
        lcopy((uint32_t)scratch, FONT_ADDR + 1024 + i, 256);
    }
    set_mode(80);
}

void draw_text_at(uint8_t x, uint8_t y, const char *s, uint8_t inv)
{
    uint8_t *d = SCREEN + (uint16_t)y * cols + x;
    while (*s && x < cols) {
        *d++ = (uint8_t)(*s++) | inv;
        x++;
    }
}

void clear_rows(uint8_t from, uint8_t to)
{
    memset(SCREEN + (uint16_t)from * cols, ' ', (uint16_t)(to - from) * cols);
    lfill(COLRAM + (uint32_t)from * cols, COL_TEXT, (uint16_t)(to - from) * cols);
}

void row_colour(uint8_t y, uint8_t col)
{
    lfill(COLRAM + (uint32_t)y * cols, col, cols);
}

/* Draw s (padded) as the inverted status bar. */
void status_line(const char *s)
{
    uint8_t i = 0, *d = SCREEN + (uint16_t)TEXT_ROWS * cols;
    while (*s && i < cols) d[i++] = (uint8_t)*s++ | 0x80;
    while (i < cols) d[i++] = ' ' | 0x80;
}

/* ---- Keyboard (hardware typing queue $D610) ----------------------------- */
uint8_t get_key(void)
{
    uint8_t k = PEEK(0xD610);
    if (k) POKE(0xD610, 0);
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

/*
 * MEGA#Markdown v1.04 - resident part of the menus: the menu bar, the
 * framed boxes, and the 1351 mouse. The drop-down menus themselves run in
 * the menu overlay (menus.c, v1.03).
 * Copyright (c) 2027 retroCombs Media, LLC. MIT License (see LICENSE).
 */
#include "mm.h"
HI_CODE

/* ---- 1351 mouse ------------------------------------------------------------
 * The 1351 in proportional mode reports its position modulo 64 in bits 1-6
 * of the two paddle (POT) lines; the left button is the joystick fire line.
 * The MEGA65 gives the paddle values of both control ports directly at
 * $D620/$D621 (port 1) and $D622/$D623 (port 2) (iomap.txt, UARTMISC:POTAX
 * etc.), the method mega65-libc mouse.c uses. Fire: $DC01 bit 4 (port 1),
 * $DC00 bit 4 (port 2), read with every keyboard column released. */
uint16_t mouse_x = 160, mouse_y = 100;
uint8_t mouse_on = 0;
static uint8_t pot[4], btn_last = 1, minit = 0;

static int8_t pot_delta(uint8_t i, uint16_t reg)
{
    uint8_t v = (uint8_t)((PEEK(reg) >> 1) & 0x3F), d = (uint8_t)((v - pot[i]) & 0x3F);
    pot[i] = v;
    if (d && d < 0x10) return (int8_t)d;
    if (d > 0x30) return (int8_t)(d - 0x40);
    return 0; /* no change, or a jump too big to be a mouse (noise) */
}

uint8_t mouse_poll(void)
{
    int16_t x = (int16_t)mouse_x, y = (int16_t)mouse_y;
    int8_t dx, dy;
    uint8_t b, click = 0;
    if (!minit) {
        minit = 1;
        pot_delta(0, 0xD620); pot_delta(1, 0xD621);
        pot_delta(2, 0xD622); pot_delta(3, 0xD623);
        return 0;
    }
    dx = (int8_t)(pot_delta(0, 0xD620) + pot_delta(2, 0xD622));
    dy = (int8_t)(pot_delta(1, 0xD621) + pot_delta(3, 0xD623));
    if (dx || dy) {
        x += dx;
        y -= dy; /* the 1351's Y count goes up as the mouse moves up */
        if (x < 0) x = 0;
        if (x > 319) x = 319;
        if (y < 0) y = 0;
        if (y > 199) y = 199;
        mouse_x = (uint16_t)x;
        mouse_y = (uint16_t)y;
        mouse_on = 1;
        spr_pointer(mouse_x, mouse_y, 1);
    }
    POKE(0xDC00, 0xFF);
    b = (uint8_t)((PEEK(0xDC01) & PEEK(0xDC00)) & 0x10);
    if (!b && btn_last && mouse_on) click = 1;
    btn_last = b;
    return click;
}

/* File list / Preferences: wait for a key, a 1351 click, or pointer motion.
 * Typing hides the pointer, matching the drop-down menus. */
uint8_t wait_ui(void)
{
    uint8_t k;
    uint16_t ox = mouse_x, oy = mouse_y;
    for (;;) {
        k = get_key();
        if (k) {
            if (mouse_on) {
                mouse_on = 0;
                spr_pointer(0, 0, 0);
            }
            return k;
        }
        if (mouse_poll()) return 0;
        if (mouse_on && (mouse_x != ox || mouse_y != oy)) return 0xFF;
    }
}

void mouse_cell(uint8_t *row, uint8_t *col)
{
    *row = (uint8_t)(mouse_y >> 3);
    *col = (uint8_t)(mouse_x / (cols == 80 ? 4 : 8));
}

static const char *const titles[] = {"File", "Edit", "Format", "View", "Prefs", "Help"};
const uint8_t title_x[] = {1, 6, 11, 18, 23, 29};
static const uint8_t title_w[] = {4, 4, 6, 4, 5, 4};
#define NMENUS 6
static const uint8_t stripes[] = {C_RED, C_ORANGE, C_YELLOW, C_GREEN, C_LBLUE, C_PURPLE};

uint8_t open_menu = 0xFF;

void cell(uint8_t x, uint8_t y, uint8_t ch, uint8_t col)
{
    SCREEN[row_off[y] + x] = ch;
    lpoke(COLRAM + row_off[y] + x, col);
}

void menu_bar_draw(void)
{
    uint8_t i, x;
    const char *t;
    memset(SCREEN, ' ' | 0x80, cols);
    lfill(COLRAM, COL_MENU, cols);
    for (i = 0; i < NMENUS; i++) {
        x = title_x[i];
        /* the open menu's title is shown un-reversed (white on blue) */
        for (t = titles[i]; *t; t++, x++)
            cell(x, 0, (uint8_t)(*t | (i == open_menu ? 0 : 0x80)), i == open_menu ? COL_TEXT : COL_MENU);
    }
    /* MEGA65 start-screen stripes at the right end */
    x = (uint8_t)(cols - 7);
    if (cols == 80) {
        x = 58;
        draw_text_at(65, 0, " MEGA#Markdown ", 0x80);
    }
    for (i = 0; i < 6; i++) cell((uint8_t)(x + i), 0, G_BLOCK, stripes[i]);
}

uint8_t menu_at(uint8_t col)
{
    uint8_t i;
    for (i = 0; i < NMENUS; i++)
        if (col + 1 >= title_x[i] && col <= title_x[i] + title_w[i]) return i;
    return 0xFF;
}

/* A framed box (white inside, frame in the menu colour): the drop-down
 * menus and the floating windows (win_open below). */
void draw_frame(uint8_t x0, uint8_t y0, uint8_t w, uint8_t h)
{
    uint8_t x, y, y1 = (uint8_t)(y0 + h - 1), x1 = (uint8_t)(x0 + w - 1);
    for (y = y0; y <= y1; y++) {
        for (x = x0; x <= x1; x++) cell(x, y, ' ', COL_TEXT);
        cell(x0, y, G_VLINE, COL_MENU);
        cell(x1, y, G_VLINE, COL_MENU);
    }
    for (x = (uint8_t)(x0 + 1); x < x1; x++) {
        cell(x, y0, G_HLINE, COL_MENU);
        cell(x, y1, G_HLINE, COL_MENU);
    }
    cell(x0, y0, G_TL, COL_MENU);
    cell(x1, y0, G_TR, COL_MENU);
    cell(x0, y1, G_BL, COL_MENU);
    cell(x1, y1, G_BR, COL_MENU);
}

/* v1.03 (Tier 1): shared floating-window helpers, resident so the
 * Preferences, file selector and Help windows in the overlays share one
 * copy: frame + title, one padded row, and the highlight bar. */
void win_open(uint8_t x, uint8_t y, uint8_t w, uint8_t h, const char *title)
{
    draw_frame(x, y, w, h);
    draw_text_at((uint8_t)(x + 2), y, title, 0);
    lfill(COLRAM + row_off[y] + x + 2, COL_HEAD, strlen(title));
}

void win_row(uint8_t x, uint8_t w, uint8_t y, const char *s, uint8_t col)
{
    memset(SCREEN + row_off[y] + x + 1, ' ', w - 2);
    draw_text_at((uint8_t)(x + 2), y, s, 0);
    lfill(COLRAM + row_off[y] + x + 1, col, w - 2);
}

void win_inv(uint8_t x, uint8_t w, uint8_t y)
{
    uint8_t i, *d = SCREEN + row_off[y] + x;
    for (i = 1; i < w - 1; i++) d[i] |= 0x80;
}

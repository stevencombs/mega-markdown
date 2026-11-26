/*
 * MEGA#Markdown v1.01 - menu bar, drop-down menus with a sprite highlight
 * bar, and the 1351 mouse.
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

/* ---- Menus ------------------------------------------------------------------ */
typedef struct {
    const char *label;
    uint8_t key; /* key code or CMD_* run by the editor */
    uint8_t sc;  /* shortcut letter; bit 7 set = MEGA+letter, else CTRL+letter */
} item_t;
#define M(c) ((uint8_t)((c) | 0x80))

static const item_t m_file[] = {
    {"New", CMD_NEW, 0}, {"Open...", CMD_OPEN, 0}, {"Save", CMD_SAVE, 0},
    {"Save as...", CMD_SAVEAS, 0},
    {"Save to floppy", 0x04, M('D')}, {"Load from floppy", 0x0C, M('L')},
    {"Save to SD card", 0x02, 'B'}, {"Load from SD card", 0x12, M('R')},
    {"Quit", 0x1B, M('Q')}};
static const item_t m_edit[] = {
    {"Undo", 0x1A, M('Z')}, {"Redo", 0x19, M('Y')}, {"Mark selection", 0x0B, M('K')},
    {"Cut", 0x18, M('X')}, {"Copy", 0xC3, M('C')}, {"Paste", 0x16, M('V')},
    {"Find", 0x06, M('F')}, {"Find next", 0x0E, M('N')}, {"Replace", 0x05, M('E')},
    {"Go to line", 0x07, M('G')}};
static const item_t m_format[] = {
    {"Heading 1", CMD_H1, 0}, {"Heading 2", CMD_H2, 0}, {"Heading 3", CMD_H3, 0},
    {"Bold", CMD_BOLD, M('B')}, {"Italic", CMD_ITAL, M('I')}, {"Inline code", CMD_CODE, 0},
    {"Code block", CMD_BLOCK, 0}, {"Bullet list", CMD_BULLET, 0},
    {"Numbered list", CMD_NUM, 0}, {"Blockquote", CMD_QUOTE, 0}, {"Link", CMD_LINK, 0},
    {"Image", CMD_IMAGE, 0}};
static const item_t m_view[] = {
    {"Preview", 0x15, M('U')}, {"80/40 columns", 0x17, M('W')},
    {"Heading outline", 0x0F, M('O')}};
static const item_t m_prefs[] = {
    {"Preferences...", CMD_PREFS, 0}, {"Next theme", CMD_THEME, 0}};
static const item_t m_help[] = {{"Keys", 0x01, M('A')}, {"About", CMD_ABOUT, 0}};

static const item_t *const menus[] = {m_file, m_edit, m_format, m_view, m_prefs, m_help};
static const uint8_t menu_n[] = {9, 10, 12, 3, 2, 2};
static const char *const titles[] = {"File", "Edit", "Format", "View", "Prefs", "Help"};
static const uint8_t title_x[] = {1, 6, 11, 18, 23, 29};
static const uint8_t title_w[] = {4, 4, 6, 4, 5, 4};
static const uint8_t stripes[] = {C_RED, C_ORANGE, C_YELLOW, C_GREEN, C_LBLUE, C_PURPLE};
#define NMENUS 6

static uint8_t open_menu = 0xFF;

static void cell(uint8_t x, uint8_t y, uint8_t ch, uint8_t col)
{
    SCREEN[(uint16_t)y * cols + x] = ch;
    lpoke(COLRAM + (uint32_t)y * cols + x, col);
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

static uint8_t bx, bw; /* open box: left column and width (with the frame) */

/* A framed box (white inside, frame in the menu colour): the drop-down
 * menus and the Preferences window (ui.c). */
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

static void draw_box(uint8_t m)
{
    const item_t *it = menus[m];
    uint8_t n = menu_n[m], i, w = 0, l, y, x;
    const char *s;
    for (i = 0; i < n; i++) {
        l = (uint8_t)strlen(it[i].label);
        if (l > w) w = l;
    }
    bw = (uint8_t)(w + 7); /* frame, space, label, 2+ spaces, shortcut (2), space, frame */
    bx = title_x[m] ? (uint8_t)(title_x[m] - 1) : 0;
    if (bx + bw > cols) bx = (uint8_t)(cols - bw);
    draw_frame(bx, 1, bw, (uint8_t)(n + 2));
    for (i = 0; i < n; i++) {
        y = (uint8_t)(i + 2);
        x = (uint8_t)(bx + 2);
        for (s = it[i].label; *s; s++) cell(x++, y, (uint8_t)*s, COL_TEXT);
        if (it[i].sc) {
            x = (uint8_t)(bx + bw - 4);
            if (it[i].sc & 0x80) cell(x, y, G_MEGA, C_LBLUE);
            else cell(x, y, '^', C_LBLUE);
            cell((uint8_t)(x + 1), y, (uint8_t)(it[i].sc & 0x7F), C_LBLUE);
        }
    }
}

static void highlight(uint8_t m, uint8_t sel, uint8_t old)
{
    uint8_t y;
    if (old != 0xFF) { /* the old row back to white text */
        y = (uint8_t)(old + 2);
        lfill(COLRAM + (uint32_t)y * cols + bx + 1, COL_TEXT, bw - 2);
        if (menus[m][old].sc) lfill(COLRAM + (uint32_t)y * cols + bx + bw - 4, C_LBLUE, 2);
    }
    y = (uint8_t)(sel + 2);
    /* blue text on the yellow sprite bar behind it */
    lfill(COLRAM + (uint32_t)y * cols + bx + 1, COL_BG, bw - 2);
    spr_bar((uint8_t)(bx + 1), y, (uint8_t)(bw - 2));
}

/* Run the menus starting with menu m. Returns the chosen item's key / command,
 * or 0 if closed with ESC or a click outside. */
uint8_t menu_run(uint8_t m, uint8_t by_mouse)
{
    uint8_t sel = 0, old, k, n, row, col, t, res = 0, redraw_box = 1;
    (void)by_mouse;
    flush_keys();
    for (;;) {
        n = menu_n[m];
        if (redraw_box) {
            editor_refresh();
            open_menu = m;
            menu_bar_draw();
            draw_box(m);
            if (sel >= n) sel = 0;
            highlight(m, sel, 0xFF);
            redraw_box = 0;
        }
        old = sel;
        k = get_key();
        if (mouse_poll()) {
            row = (uint8_t)(mouse_y >> 3);
            col = (uint8_t)(mouse_x / (cols == 80 ? 4 : 8));
            if (row == 0 && (t = menu_at(col)) != 0xFF) {
                if (t != m) { m = t; sel = 0; redraw_box = 1; }
                continue;
            }
            if (row >= 2 && row < n + 2 && col > bx && col < bx + bw - 1) {
                res = menus[m][row - 2].key;
                break;
            }
            break; /* click outside: close */
        }
        if (mouse_on) { /* hovering moves the bar */
            row = (uint8_t)(mouse_y >> 3);
            col = (uint8_t)(mouse_x / (cols == 80 ? 4 : 8));
            if (row >= 2 && row < n + 2 && col > bx && col < bx + bw - 1) sel = (uint8_t)(row - 2);
        }
        if (k) {
            if (mouse_on) {
                mouse_on = 0;
                spr_pointer(0, 0, 0);
            }
            if (k == 0x91) sel = sel ? (uint8_t)(sel - 1) : (uint8_t)(n - 1);
            else if (k == 0x11 && !(PEEK(0xD611) & 0x04)) sel = (uint8_t)((sel + 1) % n);
            else if (k == 0x1D) { m = (uint8_t)((m + 1) % NMENUS); sel = 0; redraw_box = 1; }
            else if (k == 0x9D) { m = m ? (uint8_t)(m - 1) : (uint8_t)(NMENUS - 1); sel = 0; redraw_box = 1; }
            else if (k == 0x0D) { res = menus[m][sel].key; break; }
            else if (k == 0x1B || k == 0x03 || k == 0x10 || k == 0xD0 || k == 0x11) break;
        }
        if (sel != old && !redraw_box) highlight(m, sel, old);
    }
    spr_bar(0, 0, 0);
    open_menu = 0xFF;
    editor_refresh();
    return res;
}

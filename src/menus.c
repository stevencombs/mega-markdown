/*
 * MEGA#Markdown v1.05 - the drop-down menus with the sprite highlight bar.
 * This is the menu overlay (v1.03): menu_ov runs in the $B800 window, called
 * through menu_run (stage3.c); the menu bar, boxes and mouse stay resident
 * (menu.c).
 * Copyright (c) 2027 retroCombs Media, LLC. MIT License (see LICENSE).
 */
#include "mm.h"

extern const uint8_t title_x[];
extern uint8_t open_menu;
void cell(uint8_t x, uint8_t y, uint8_t ch, uint8_t col);
#define NMENUS 6

/* The menu tables (and their labels) stay resident in $A000-$B7FF, so the
 * overlay is code only (bank 1 store limit, ld/link.ld). */
#pragma clang section rodata=".hirodata"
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
/* v1.03: every Format item has a MEGA+key shortcut (editor.c fmt_key). */
static const item_t m_format[] = {
    {"Heading 1", CMD_H1, M('1')}, {"Heading 2", CMD_H2, M('2')}, {"Heading 3", CMD_H3, M('3')},
    {"Bold", CMD_BOLD, M('B')}, {"Italic", CMD_ITAL, M('I')}, {"Inline code", CMD_CODE, M('T')},
    {"Code block", CMD_BLOCK, M('M')}, {"Bullet list", CMD_BULLET, M('*')},
    {"Numbered list", CMD_NUM, M('+')}, {"Blockquote", CMD_QUOTE, M('@')}, {"Link", CMD_LINK, M('J')},
    {"Image", CMD_IMAGE, M('S')}, {"Horizontal rule", CMD_HR, M('-')},
    {"Task item", CMD_TASK, M('5')}}; /* v1.04 */
static const item_t m_view[] = {
    {"Preview", 0x15, M('U')}, {"80/40 columns", 0x17, M('W')},
    {"Heading outline", 0x0F, M('O')}};
static const item_t m_prefs[] = {
    {"Preferences...", CMD_PREFS, 0}, {"Next theme", CMD_THEME, 0}};
static const item_t m_help[] = {{"Keys", 0x01, M('A')}, {"About", CMD_ABOUT, 0}};

static const item_t *const menus[] = {m_file, m_edit, m_format, m_view, m_prefs, m_help};
static const uint8_t menu_n[] = {9, 10, 14, 3, 2, 2};
#pragma clang section rodata=""
static uint8_t bx, bw; /* open box: left column and width (with the frame) */

static void draw_box(uint8_t m)
{
    const item_t *it = menus[m];
    uint8_t n = menu_n[m], i, w = 0, l, y, x;
    const char *s;
    for (i = 0; i < n; i++) {
        l = (uint8_t)strlen(it[i].label);
        if (l > w) w = l;
    }
    bw = (uint8_t)(w + 8); /* frame, space, label, 2+ spaces, shortcut (2), space, frame (v1.03: one wider) */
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
        lfill(COLRAM + row_off[y] + bx + 1, COL_TEXT, bw - 2);
        if (menus[m][old].sc) lfill(COLRAM + row_off[y] + bx + bw - 4, C_LBLUE, 2);
    }
    y = (uint8_t)(sel + 2);
    /* blue text on the yellow sprite bar behind it */
    lfill(COLRAM + row_off[y] + bx + 1, COL_BG, bw - 2);
    spr_bar((uint8_t)(bx + 1), y, (uint8_t)(bw - 2));
}

/* Run the menus starting with menu m. Returns the chosen item's key / command,
 * or 0 if closed with ESC or a click outside. */
uint8_t menu_ov(uint8_t m, uint8_t by_mouse)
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
            else if (k == 0x11 && !(PEEK(0xD611) & 0x04)) sel = (uint8_t)(sel + 1 < n ? sel + 1 : 0);
            else if (k == 0x1D) { m = (uint8_t)(m + 1 < NMENUS ? m + 1 : 0); sel = 0; redraw_box = 1; }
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

/*
 * MEGA#Markdown v1.04 - the UI overlay (runs in the $BC00 window, see
 * ld/link.ld): help and about pages, the loading screen, Preferences, the
 * file browser and the unsaved-changes / recovery prompts.
 * Built without LTO so every string here lives in the overlay.
 * Copyright (c) 2027 retroCombs Media, LLC. MIT License (see LICENSE).
 */
#include "mm.h"

/* ---- Help -------------------------------------------------------------------- */
/* Help pages: one string, lines end in \n, pages end in \f. Kept in the
 * $A000+ region with the code that shows it. */
static const char help_text[] =
    "MEGA#Markdown " MM_VERSION "   HELP 1/3" "\n"
    "(c) 2027 retroCombs Media, LLC  MIT" "\n"
    "" "\n"
    "CTRL+P / MEGA+P  menus (or click bar)" "\n"
    "  LEFT/RIGHT menu  UP/DOWN item" "\n"
    "  RETURN choose    ESC close" "\n"
    "CTRL+U / MEGA+U  preview (ESC back)" "\n"
    "  in preview: P = Preferences window" "\n"
    "CAPS LOCK down=80 col, up=40 col" "\n"
    "CTRL+W / MEGA+W / F7  switch 80/40" "\n"
    "CTRL+A / MEGA+A / F1  this help" "\n"
    "CTRL+D / MEGA+D / F3  save floppy" "\n"
    "CTRL+L / MEGA+L / F4  load floppy" "\n"
    "CTRL+B / F5  save SD (NOTES.MD 64KB)" "\n"
    "CTRL+R / MEGA+R / F6  load SD" "\n"
    "CTRL+Q / File > Quit  quit" "\n"
    "ESC backs out; unsaved asks first" "\n"
    "Format: MEGA+key shortcuts (page 3)" "\n"
    "File menu: New, Open, Save, Save as" "\n"
    "Prefs menu: themes, autosave, sounds" "\n"
    "" "\n"
    "Any key: next page" "\n"
    "\f"
    "HELP 2/3" "\n"
    "CTRL+Z / MEGA+Z  undo (20 steps)" "\n"
    "CTRL+Y / MEGA+Y  redo" "\n"
    "CTRL+K / MEGA+K  mark: start selection" "\n"
    "CTRL+C / MEGA+C  copy (no mark: line)" "\n"
    "CTRL+X / MEGA+X  cut  (no mark: line)" "\n"
    "CTRL+V / MEGA+V  paste" "\n"
    "CTRL+F / MEGA+F  find (any case)" "\n"
    "CTRL+N / MEGA+N  find next" "\n"
    "CTRL+E / MEGA+E  replace: Y/N/A/ESC" "\n"
    "CTRL+G / MEGA+G  go to line ($=end)" "\n"
    "CTRL+O / MEGA+O  heading outline" "\n"
    "Cursor keys move   HOME line start" "\n"
    "MEGA+LEFT/RIGHT  word back/forward" "\n"
    "MEGA+UP/DOWN  top/bottom of document" "\n"
    "DEL backspace   INST delete right" "\n"
    "RETURN new line   TAB 4 spaces" "\n"
    "* - + or 1. lists continue on RETURN;" "\n"
    "  RETURN on an empty marker ends it" "\n"
    "1351 mouse: click the menus, items," "\n"
    "  or text to move the cursor" "\n"
    "Any key: next page" "\n"
    "\f"
    "SELECTING TEXT (v1.03)   HELP 3/3" "\n"
    "SHIFT+cursor keys  select text" "\n"
    "  (use left SHIFT with LEFT / UP)" "\n"
    "Cursor keys alone clear the selection" "\n"
    "Then CTRL+C copy, CTRL+X cut, DEL," "\n"
    "  type over it, or format it" "\n"
    "" "\n"
    "FORMAT SHORTCUTS (MEGA+key)" "\n"
    "MEGA+1/2/3  heading 1, 2, 3" "\n"
    "MEGA+B bold       MEGA+I italic" "\n"
    "MEGA+T inline code" "\n"
    "MEGA+M code block" "\n"
    "MEGA+* bullet     MEGA++ numbered" "\n"
    "MEGA+@ blockquote MEGA+J link" "\n"
    "MEGA+S image      MEGA+5 task item" "\n"
    "MEGA+- horizontal rule" "\n"
    "MEGA+5 on a task ticks/unticks [x]" "\n"
    "A selection is wrapped or prefixed" "\n"
    "" "\n"
    "Any key: back to the text" "\n"
    "\f";
static const char about_text[] =
    "MEGA#Markdown " MM_VERSION "\n"
    "\n"
    "A Markdown editor for the MEGA65.\n"
    "(c) 2027 retroCombs Media, LLC  MIT\n"
    "retroCombs.com\n"
    "Built with AI help. paypal.me/stevencombs\n"
    "\n"
    "Any key: back to the text\n"
    "\f";

/* Show one page (up to \f) as a floating window over the editor (v1.03,
 * like Preferences and the file selector): the page's first line is the
 * frame title, the rest fill the window (23 rows: 21 text rows). 80
 * columns: 44 wide, centred; 40 columns: the full 40. Waits for a key and
 * returns the next page; help_ov redraws the editor when Help closes. */
static const char *show_page(const char *t)
{
    uint8_t w = cols == 80 ? 44 : 40, x0 = (uint8_t)((cols - w) / 2), y = TEXT_TOP, x;
    uint8_t m = cols == 80 ? 3 : 1;   /* left margin inside the frame */
    uint8_t *d;
    char title[40], *p = title;
    *p++ = ' ';
    while (*t != '\n') *p++ = *t++;
    t++;
    *p++ = ' ';
    *p = 0;
    win_open(x0, TEXT_TOP, w, TEXT_ROWS, title);
    while (*t && *t != '\f') {
        y++;
        d = SCREEN + row_off[y] + x0 + m;
        for (x = 0; *t && *t != '\n' && *t != '\f'; t++)
            if (x++ < w - 1 - m) *d++ = (uint8_t)*t;
        if (*t == '\n') t++;
    }
    while (wait_key() == 0x03) {}
    return *t ? t + 1 : t;
}

void help_ov(uint8_t about)
{
    msg[0] = 0;
    draw_status();
    if (about) {
        splash_ov(1);
        show_page(about_text);
    } else {
        show_page(show_page(show_page(help_text)));
    }
    editor_refresh();
}


/* ---- Loading screen ------------------------------------------------------- */
static const uint8_t rainbow[6] = {C_RED, C_ORANGE, C_YELLOW, C_GREEN, C_LBLUE, C_PURPLE};

#define put_c cell

static void centre(uint8_t y, const char *s, uint8_t col)
{
    uint8_t n = (uint8_t)strlen(s), x = (uint8_t)((cols - n) / 2), i;
    draw_text_at(x, y, s, 0);
    for (i = 0; i < n; i++) lpoke(COLRAM + row_off[y] + x + i, col);
}

/* Balanced MEGA65 start-screen stripes on both sides of the title: on the
 * left red..purple run toward the title, on the right they mirror it. */
static void stripes(uint8_t y, uint8_t tw)
{
    uint8_t w = cols == 80 ? 4 : 1, gap = 2, i, j, l, r;
    uint8_t tx = (uint8_t)((cols - tw) / 2);
    l = (uint8_t)(tx - gap - 6 * w);
    r = (uint8_t)(tx + tw + gap);
    for (i = 0; i < 6; i++)
        for (j = 0; j < w; j++) {
            put_c((uint8_t)(l + i * w + j), y, G_BLOCK, rainbow[i]);
            put_c((uint8_t)(r + (5 - i) * w + j), y, G_BLOCK, rainbow[i]);
        }
}

void splash_ov(uint8_t wait)
{
    uint8_t y, s0, ticks = 0, k = 0;
    clear_rows(0, 25);
    for (y = 7; y <= 9; y++) stripes(y, sizeof("MEGA#Markdown v" MM_VERSION) - 1);
    centre(8, "MEGA#Markdown v" MM_VERSION, 1);
    centre(12, "Published by retroCombs Media, LLC", th_text);
    if (cols == 80) {
        centre(14, "Copyright (C) 2027 retroCombs Media, LLC - MIT License", th_status);
    } else {
        centre(14, "Copyright (C) 2027", th_status);
        centre(15, "retroCombs Media, LLC - MIT License", th_status);
    }
    centre(21, "Press any key...", 12);
    sound(2);
    /* any key, or about 4 seconds (RTC seconds ticks) */
    s0 = rtc_bcd(0);
    while (wait || ticks < 4) {
        k = get_key();
        if (k && k != 0x03) break; /* RUN/STOP does nothing */
        y = rtc_bcd(0);
        if (y != s0) { s0 = y; ticks++; }
    }
    flush_keys();
}

/* ---- Prompts on the status bar -------------------------------------------- */
static uint8_t ask(const char *q)
{
    uint8_t k;
    status_line(q);
    flush_keys();
    k = wait_key();
    if (k >= 'A' && k <= 'Z') k += 32;
    return k;
}

uint8_t unsaved_ov(void)
{
    uint8_t k;
    for (;;) {
        k = ask(cols == 80 ? " UNSAVED CHANGES: [S]AVE  [D]ISCARD  [C]ANCEL"
                           : " UNSAVED: [S]AVE [D]ISCARD [C]ANCEL");
        if (k == 'd') return 1;
        if (k == 'c' || k == 0x1B) return 0;
        if (k == 's') {
            if (cur_dev == 1) sd_save(); else floppy_save();
            return !dirty;
        }
    }
}

uint8_t recover_ov(void)
{
    uint32_t L;
    uint8_t k;
    char line[48], *p;
    lcopy(RECOVER_HDR + 4, (uint32_t)&L, 4);
    p = put_str(line, " RECOVER ");
    p = put_u32(p, L);
    put_str(p, " BYTES FROM LAST TIME? Y/N")[0] = 0;
    for (;;) {
        k = ask(line);
        if (k == 'y') return 1;
        if (k == 'n' || k == 0x1B) return 0;
    }
}

/* ---- Preferences ---------------------------------------------------------- */
static const char *const theme_names[NTHEMES] = {"Classic MEGA65 Blue", "Dark Charcoal", "Retro Amber", "Retro Green"};
#define NP 15
static const char *const plabel[NP] = {
    "Editor theme", "Preview theme", "Line endings", "Autosave", "Autosave every",
    "SID sounds", "Loading screen", "Status: date", "Status: clock",
    "Status: counts", "Status: line/col", "Status: filename", "Status: autosave",
    "Line numbers", "Save preferences (MM.CFG, floppy)"};

static uint8_t *pval(uint8_t i)
{
    static uint8_t *const v[14] = {&prefs.theme, &prefs.ptheme, &prefs.crlf, &prefs.autosave,
        &prefs.as_min, &prefs.sound, &prefs.splash, &prefs.st_date, &prefs.st_clock,
        &prefs.st_counts, &prefs.st_pos, &prefs.st_file, &prefs.st_as, &prefs.lnum};
    return v[i];
}

/* Preferences is a framed window over the editor or the preview (v1.01).
 * 80 columns: 48 wide; 40 columns: 38 wide (labels max 16 characters,
 * values max 19). Rows: frame + title, 15 items (v1.02: Line numbers), a blank row, the key
 * hint (or a message), frame. */
#define PW_H (NP + 4)
#define PW_Y (TEXT_TOP + (TEXT_ROWS - PW_H) / 2)
static uint8_t pw_x, pw_w;

#define pw_text(x, y, s) draw_text_at((x), (y), (s), 0)

static void prefs_hint(const char *h) { win_row(pw_x, pw_w, PW_Y + PW_H - 2, h, COL_HEAD); }

static void prefs_draw(uint8_t sel)
{
    uint8_t i, y, *v, lx, vx;
    char line[24], *p;
    pw_w = cols == 80 ? 48 : 38;
    pw_x = (uint8_t)((cols - pw_w) / 2);
    lx = (uint8_t)(pw_x + (cols == 80 ? 3 : 1));
    vx = (uint8_t)(pw_x + (cols == 80 ? 24 : 18));
    win_open(pw_x, PW_Y, pw_w, PW_H, " PREFERENCES ");
    for (i = 0; i < NP; i++) {
        y = (uint8_t)(PW_Y + 1 + i);
        pw_text(lx, y, plabel[i]);
        if (i < 14) {
            v = pval(i);
            if (i < 2) p = put_str(line, theme_names[*v]);
            else if (i == 2) p = put_str(line, *v ? "CRLF" : "LF");
            else if (i == 4) { p = put_u32(line, *v); p = put_str(p, " min"); }
            else p = put_str(line, *v ? "On" : "Off");
            *p = 0;
            pw_text(vx, y, line);
        }
        if (i == sel) win_inv(pw_x, pw_w, y);
    }
    prefs_hint(cols == 80 ? "UP/DOWN choose  LEFT/RIGHT change  ESC done"
                          : "UP/DN  LEFT/RIGHT change  ESC");
}

/* Live theme change over the preview: the preview code is not loaded
 * while this overlay runs, so swap the old theme's colours for the new
 * ones in colour RAM (rows 1-24) and redraw the menu bar. */
static void recolour(const uint8_t *o)
{
    uint8_t row[80], y, x, c, j;
    const uint8_t n[4] = {th_text, th_head, th_status, th_menu};
    for (y = TEXT_TOP; y <= STATUS_ROW; y++) {
        lcopy(COLRAM + row_off[y], (uint32_t)row, cols);
        for (x = 0; x < cols; x++) {
            c = row[x] & 0x0F;
            for (j = 0; j < 4; j++)
                if (c == o[j]) { row[x] = (uint8_t)((row[x] & 0xF0) | n[j]); break; }
        }
        lcopy((uint32_t)row, COLRAM + row_off[y], cols);
    }
    menu_bar_draw();
}

/* over_preview: 1 = the window sits on the preview, 0 = on the editor.
 * The theme that is on screen (editor or preview theme) changes live. */
void prefs_ov(uint8_t over_preview)
{
    uint8_t sel = 0, k, *v, max, old[4], row, col;
    for (;;) {
        prefs_draw(sel);
        if (mouse_on) { /* hovering moves the highlight, like the menus */
            mouse_cell(&row, &col);
            if (row >= (uint8_t)(PW_Y + 1) && row < (uint8_t)(PW_Y + 1 + NP) &&
                col > pw_x && col < (uint8_t)(pw_x + pw_w - 1)) {
                k = (uint8_t)(row - (PW_Y + 1));
                if (k != sel) { sel = k; continue; }
            }
        }
        k = wait_ui();
        if (k == 0xFF) continue;
        if (!k) { /* click a row to choose / change; header or outside closes */
            mouse_cell(&row, &col);
            if (row >= (uint8_t)(PW_Y + 1) && row < (uint8_t)(PW_Y + 1 + NP) &&
                col > pw_x && col < (uint8_t)(pw_x + pw_w - 1)) {
                k = (uint8_t)(row - (PW_Y + 1));
                if (k != sel) { sel = k; continue; }
                k = 0x0D;
            } else return;
        }
        sound(0);
        if (k == 0x91) sel = sel ? sel - 1 : NP - 1;
        else if (k == 0x11) sel = sel + 1 < NP ? sel + 1 : 0;
        else if (k == 0x1B) return;
        else if (k == 0x0D && sel == 14) {
            prefs_save();
            prefs_hint(msg[0] ? msg : "SAVED (MM.CFG)  ANY KEY");
            while (wait_key() == 0x03) {}
            msg[0] = 0;
        } else if ((k == 0x0D || k == 0x1D || k == 0x9D || k == ' ') && sel < 14) {
            v = pval(sel);
            max = sel < 2 ? NTHEMES - 1 : sel == 4 ? 30 : 1;
            if (k == 0x9D) *v = *v ? *v - 1 : max;
            else *v = *v < max ? *v + 1 : (sel == 4 ? 1 : 0);
            if (sel == over_preview) {          /* the theme on screen */
                old[0] = th_text; old[1] = th_head; old[2] = th_status; old[3] = th_menu;
                apply_theme(*v);
                if (over_preview) recolour(old);
                else editor_refresh();
            } else if (!over_preview && sel == 13) {
                editor_refresh();               /* line numbers, live (v1.02) */
            } else if (!over_preview && sel > 6) {
                draw_status();                  /* status bar items, live */
            }
        }
    }
}

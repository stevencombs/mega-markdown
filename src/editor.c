/*
 * MEGA#Markdown v1.05 - the editor: display, cursor, lists, selection and
 * clipboard, undo/redo keys, find & replace, go to line, heading outline,
 * status bar and the main loop.
 * Copyright (c) 2027 retroCombs Media, LLC. MIT License (see LICENSE).
 */
#include "mm.h"
#include <stdlib.h>

uint32_t top = 0;            /* logical position of the first shown row */
uint32_t mark = NO_MARK;     /* selection anchor (the cursor is the other end) */
uint8_t mark_mode = 0;       /* v1.03: 1 = set by Mark (MEGA+K): plain cursor keys extend it */
static uint32_t clip_len = 0;
static uint8_t bs_chain = 0;
static char find_text[32], repl_text[32], numbuf[8];

/* ---- Rows (soft word wrap at the screen width) ------------------------ */
/* Start of the display row after the one starting at p, or END_POS when
 * the row runs to the end of the text. A row breaks after the last space
 * that fits; only a word longer than the screen width is cut. */
static uint8_t rowbuf[82];
uint8_t gut = 0, tw = 80;   /* v1.02 line numbers gutter, text width */
static uint32_t next_row(uint32_t p)
{
    uint32_t L = text_len(), left;
    uint8_t i, n, c, last = 0xFF;
    if (p >= L) return END_POS;
    left = L - p;
    n = (left > tw) ? (uint8_t)(tw + 1) : (uint8_t)left;
    buf_read(p, rowbuf, n); /* one DMA read instead of a char_at per column */
    for (i = 0; i < n && i < tw; i++) {
        c = rowbuf[i];
        if (c == '\n') return p + i + 1;
        if (c == ' ') last = i;
    }
    if (n < tw) return END_POS;     /* the text ends inside this row */
    if (n == tw) return p + tw;   /* exactly full last row: cursor goes below */
    if (rowbuf[tw] == '\n') return p + tw; /* full row, newline follows */
    if (last == 0xFF) return p + tw;          /* one long word: hard break */
    return p + last + 1;
}

HI_CODE
static uint32_t row_start(uint32_t p)
{
    uint32_t r = line_start(p), n;
    for (;;) {
        n = next_row(r);
        if (n == END_POS || n > p) return r;
        r = n;
    }
}
#pragma clang section text="" rodata=""

/* Highest cursor column in the row starting at r (never underflows). */
HI_CODE
static uint32_t row_limit(uint32_t r)
{
    uint32_t n = next_row(r), L = text_len();
    if (n == END_POS) return L > r ? L - r : 0;
    return n > r ? n - r - 1 : 0;
}
#pragma clang section text="" rodata=""

static void cursor_up(void)
{
    uint32_t rs = row_start(gs), col = gs - rs, prs, lim;
    if (rs == 0) return;
    prs = row_start(rs - 1);
    lim = row_limit(prs);
    if (col > lim) col = lim;
    gap_to(prs + col);
}

static void cursor_down(void)
{
    uint32_t rs = row_start(gs), col = gs - rs, nr, lim;
    nr = next_row(rs);
    if (nr == END_POS || nr > text_len()) return;
    lim = row_limit(nr);
    if (col > lim) col = lim;
    gap_to(nr + col);
}

static void keep_cursor_visible(void)
{
    uint32_t rs, r;
    uint8_t n, k;
    if (top > text_len()) top = 0;
    top = row_start(top);
    rs = row_start(gs);
    if (rs < top) {
        top = rs;
        return;
    }
    r = top;
    n = 0;
    while (r != END_POS && r < rs && n < TEXT_ROWS) {
        r = next_row(r);
        n++;
    }
    if (n >= TEXT_ROWS) {
        top = rs;
        for (k = 0; k < TEXT_ROWS - 1 && top > 0; k++) top = row_start(top - 1);
    }
}

HI_CODE
/* ---- Line numbers gutter (v1.02) ---------------------------------------- */
/* lnd: the line number of the row being drawn as 4 right-aligned digits
 * (a decimal counter, so drawing needs no division). Past 9999 it shows
 * the last 4 digits. ln_first = 1 if the row starts a line. */
static char lnd[4];
static uint8_t ln_first;

/* Line of the first shown row: the cursor's line minus the line ends
 * between top and the cursor (top is never after the cursor). */
__attribute__((noinline)) static void top_line(void)
{
    char t[8];
    uint8_t n, i;
    uint16_t k = nl_before_gap(top);
    ln_first = !top || nl_before_gap(top - 1) != k;
    n = (uint8_t)(put_u32(t, cur_line - k) - t);
    for (i = 0; i < 4; i++) lnd[3 - i] = i < n ? t[n - 1 - i] : ' ';
}

__attribute__((noinline)) static void ln_inc(void)
{
    uint8_t i = 3;
    for (;;) {
        if (lnd[i] == ' ') { lnd[i] = '1'; return; }
        if (lnd[i] != '9') { lnd[i]++; return; }
        lnd[i] = '0';
        if (!i) return;
        i--;
    }
}

/* Gutter of screen row y: the number (show = 1) or blank, then a space. */
__attribute__((noinline)) static void gutter(uint8_t y, uint8_t show)
{
    uint8_t *d = SCREEN + row_off[y];
    memset(d, ' ', GUTTER);
    if (show) memcpy(d, lnd, 4);
}

/* ---- Status bar ------------------------------------------------------- */
static const char months[] = "JANFEBMARAPRMAYJUNJULAUGSEPOCTNOVDEC";
static char *put_bcd(char *p, uint8_t v)
{
    *p++ = (char)('0' + (v >> 4));
    *p++ = (char)('0' + (v & 15));
    return p;
}

void draw_status(void)
{
    char line[100];
    char *p = line;
    uint32_t col = gs - line_start(gs) + 1;
    uint8_t w = cols == 80, m;
    extern uint8_t as_hh, as_mm;
    p = put_str(p, " ");
    if (w) p = put_str(p, "MEGA#Markdown " MM_VERSION "  ");
    /* At 40 columns a message replaces the whole bar (messages are kept to
     * 38 characters), so it is never cut off. */
    if ((w || !msg[0]) && prefs.st_file) {
        p = put_str(p, cur_name);
        p = put_str(p, dirty ? "* " : "  ");
    }
    if (msg[0]) {
        p = put_str(p, msg);
    } else {
        if (prefs.st_pos) {
            p = put_str(p, w ? "Ln " : "L");
            p = put_u32(p, cur_line);
            p = put_str(p, w ? " Col " : ":");
            p = put_u32(p, col);
            p = put_str(p, " ");
        }
        if (prefs.st_counts) {
            if (!w) p = put_str(p, "W");
            p = put_u32(p, wc_words);
            p = put_str(p, w ? (wc_ready ? " words " : "~words ") : (wc_ready ? " C" : "~C"));
            p = put_u32(p, text_len());
            p = put_str(p, w ? " chars " : " ");
        }
        if (mark != NO_MARK) p = put_str(p, "SEL ");
        if (prefs.st_as && prefs.autosave) {
            p = put_str(p, "AS");
            if (as_flag && w) { *p++ = ' '; p = put_bcd(p, as_hh); *p++ = ':'; p = put_bcd(p, as_mm); }
            *p++ = ' ';
        }
        if (prefs.st_date && w) {
            p = put_bcd(p, rtc_bcd(3));
            *p++ = '-';
            m = rtc_bcd(4);
            m = (uint8_t)((m >> 4) * 10 + (m & 15));
            if (m < 1 || m > 12) m = 1;
            memcpy(p, months + (m - 1) * 3, 3);
            p += 3;
            p = put_str(p, "-20");
            p = put_bcd(p, rtc_bcd(5));
            *p++ = ' ';
        }
        if (prefs.st_clock) {
            p = put_bcd(p, rtc_bcd(2));
            *p++ = ':';
            p = put_bcd(p, rtc_bcd(1));
        }
    }
    *p = 0;
    /* too long for 80 columns: drop the "MEGA#Markdown 0.7 Beta  " title */
    if (w && p - line > cols) memmove(line + 1, line + sizeof("MEGA#Markdown " MM_VERSION "  "), (uint8_t)(p - line - sizeof("MEGA#Markdown " MM_VERSION "  ") + 1));
    if (strlen(line) > cols) line[cols] = 0;
    status_line(line);
}

#pragma clang section text="" rodata=""
/* ---- Redraw ------------------------------------------------------------ */
static void sel_range(uint32_t *a, uint32_t *b)
{
    if (mark == NO_MARK || mark == gs) { *a = *b = END_POS; return; }
    if (mark > text_len()) mark = text_len();
    if (mark < gs) { *a = mark; *b = gs; } else { *a = gs; *b = mark; }
}

/* v1.04 (M3): dirty-row redraw. After a full redraw lr_* record the
 * cursor's row (start, next row start, screen row) and the text length.
 * Typing or deleting one non-newline character next to the cursor with no
 * selection (type_char, backspace, delete_forward set dr_keep; dr_lo is the
 * lowest position they touched) then redraws only that row when the row
 * still starts at lr_rs and the next row starts exactly where the length
 * change puts it: then no row above can have changed (an edit at or after
 * lr_rs can only move the row above's break, which moves this row's start)
 * and every row below shows the same text one or more positions later.
 * Anything else (reflow, scrolling, selection, gutter, columns, menus,
 * windows, the mouse) clears dr_ok and the next redraw is a full one. */
static uint32_t lr_rs, lr_nr, lr_len, dr_lo = END_POS;
static uint8_t lr_y, lr_gut, lr_cols;
uint8_t dr_ok, dr_arm, dr_keep;

__attribute__((noinline)) static void dr_touch(uint32_t p)
{
    dr_keep = 1;
    if (p < dr_lo) dr_lo = p;
}

/* Draw text row y (0-based) from logical position r; n = next_row(r)
 * (rowbuf holds the row). Positions become 8-bit offsets in the row first
 * (255 = not in this row), so the column loop needs no 32-bit compares.
 * Returns 1 if the row ends with a newline. */
static uint8_t row_a, row_b;
HI_CODE
__attribute__((noinline)) static uint8_t rel8(uint32_t p, uint32_t r, uint8_t before)
{
    if (p < r) return before;
    p -= r;
    return p > 254 ? 255 : (uint8_t)p;
}
#pragma clang section text="" rodata=""
/* Row painting runs only while the editor owns $A000, never during a KERNAL call. */
HI_CODE
__attribute__((noinline)) static uint8_t draw_row(uint8_t y, uint32_t r, uint32_t n, uint32_t s0, uint32_t s1)
{
    uint8_t ln = rel8(n == END_POS ? text_len() : n, r, 0);
    uint8_t cg = rel8(gs, r, 255), a0 = rel8(s0, r, 0), b1 = rel8(s1, r, 0);
    uint8_t i = 0, c = 0, a = 0, b = 0;
    uint8_t *d = SCREEN + row_off[y + TEXT_TOP] + gut;
    for (; i < ln && i < tw; i++) {
        c = rowbuf[i];  /* v1.03: next_row() already DMA-read this row */
        if (c == '\n') break;
        if (c < 32 || c > 126) c = ' ';
        if (i == cg) c |= 0x80;
        if (i >= a0 && i < b1) {
            c |= 0x80;
            if (b == 0) a = i;
            b = i + 1;
        }
        d[i] = c;
    }
    if (i < tw && i == cg && (i < ln || n == END_POS)) d[i++] = ' ' | 0x80;
    while (i < tw) d[i++] = ' ';
    row_a = a;
    row_b = b;
    return c == '\n';
}
#pragma clang section text="" rodata=""

/* Returns 0 if it stopped early because a key arrived (the hardware typing
 * queue holds only a few keys, so keys come first; the main loop redraws
 * again once the queue is empty). */
static uint8_t full_redraw;
static uint8_t redraw(void)
{
    uint32_t r, n, s0, s1, rs;
    uint8_t y, nl = 0;
    gut = prefs.lnum ? GUTTER : 0;
    tw = (uint8_t)(cols - gut);
    /* M3: only the cursor's row changed */
    if (dr_ok && !full_redraw && mark == NO_MARK && gut == lr_gut && cols == lr_cols
        && (dr_lo == END_POS || dr_lo >= lr_rs) && row_start(gs) == lr_rs) {
        n = next_row(lr_rs);
        r = text_len();
        if (n == (lr_nr == END_POS ? END_POS : lr_nr + (r - lr_len))) {
            draw_row(lr_y, lr_rs, n, END_POS, END_POS);
            lr_nr = n;
            lr_len = r;
            dr_lo = END_POS;
            draw_status();
            return 1;
        }
    }
    dr_ok = 0;
    keep_cursor_visible();
    sel_range(&s0, &s1);
    rs = row_start(gs);
    if (gut) { top_line(); nl = ln_first; }
    r = top;
    for (y = 0; y < TEXT_ROWS; y++) {
        if (!full_redraw && PEEK(0xD610)) return 0;
        row_a = row_b = 0;
        if (gut) gutter((uint8_t)(y + TEXT_TOP), r != END_POS && nl);
        if (r != END_POS) {
            n = next_row(r);
            if (r == rs) { lr_y = y; lr_nr = n; }
            nl = draw_row(y, r, n, s0, s1);  /* the next row starts a new line */
            if (nl && gut) ln_inc();
            r = n;
        } else {
            memset(SCREEN + row_off[y + TEXT_TOP] + gut, ' ', tw);
        }
        row_colour(y + TEXT_TOP, COL_TEXT);
        if (gut) lfill(COLRAM + row_off[y + TEXT_TOP], COL_MENU, GUTTER);
        if (row_b > row_a) lfill(COLRAM + row_off[y + TEXT_TOP] + gut + row_a, COL_SEL, row_b - row_a);
    }
    menu_bar_draw();
    draw_status();
    lr_rs = rs;
    lr_len = text_len();
    lr_gut = gut;
    lr_cols = cols;
    dr_lo = END_POS;
    dr_ok = s0 == END_POS;
    return 1;
}

void editor_refresh(void)
{
    full_redraw = 1;
    redraw();
    full_redraw = 0;
}

/* ---- Bottom-bar prompt ------------------------------------------------- */
/* Edit buf (keeps its old text) on the status row. RETURN = 1, ESC = 0. */
static uint8_t prompt(const char *label, char *buf, uint8_t max)
{
    char line[100];
    uint8_t n = (uint8_t)strlen(buf), k;
    char *p;
    flush_keys();
    for (;;) {
        p = put_str(line, " ");
        p = put_str(p, label);
        p = put_str(p, buf);
        p = put_str(p, "_");
        *p = 0;
        status_line(line);
        k = wait_key();
        if (k == 0x0D) return 1;
        if (k == 0x1B || k == 0x03) return 0;
        if (k == 0x14) {
            if (n) buf[--n] = 0;
        } else if (k >= 32 && k <= 126 && n < max - 1) {
            buf[n++] = (char)k;
            buf[n] = 0;
        }
    }
}

/* ---- Editing helpers ----------------------------------------------------- */
static void delete_selection(void)
{
    uint32_t a, b;
    sel_range(&a, &b);
    mark = NO_MARK;
    if (a == END_POS) return;
    edit_delete(a, b - a);
}

static void type_char(uint8_t c)
{
    if (mark != NO_MARK) {          /* typing replaces the selection: one undo step */
        undo_group();
        delete_selection();
        edit_insert_char_join(c);
        return;
    }
    if (c != '\n') dr_touch(gs);   /* v1.04 M3 */
    edit_insert_char(c);
}

static void backspace(void)
{
    if (mark != NO_MARK) {
        undo_group();
        delete_selection();
        return;
    }
    if (gs == 0) { dr_keep = 1; return; }
    if (char_at(gs - 1) != '\n') dr_touch(gs - 1);   /* v1.04 M3 */
    if (!bs_chain || bs_chain >= 32) {
        undo_group();
        bs_chain = 0;
    }
    edit_delete(gs - 1, 1);
    bs_chain++;
}

static void delete_forward(void)
{
    if (mark != NO_MARK) {
        undo_group();
        delete_selection();
        return;
    }
    if (gs >= text_len()) return;
    if (char_at(gs) != '\n') dr_touch(gs);   /* v1.04 M3 */
    undo_group();
    edit_delete(gs, 1);
}

static void insert_bytes(const char *t)
{
    edit_insert(gs, (uint32_t)t, strlen(t));
}

/* RETURN with Markdown list continuation: a line starting (after any
 * indent) with "* ", "- ", "+ " or "N. " gets the same marker on the next
 * line ("N+1. " for numbers). RETURN on a line holding only the marker
 * removes it, which ends the list. The whole RETURN is one undo step. */
static void do_return(void)
{
    uint32_t ls, L, p, q, num = 0;
    uint8_t ind = 0, nd = 0, c, mark_ch = 0, k;
    char tmp[16], *t;
    undo_group();
    if (mark != NO_MARK) delete_selection();
    ls = line_start(gs);
    L = text_len();
    p = ls;
    while (p < L && char_at(p) == ' ' && ind < 60) { ind++; p++; }
    c = (p < L) ? char_at(p) : 0;
    if ((c == '*' || c == '-' || c == '+') && p + 1 < L && char_at(p + 1) == ' ') {
        mark_ch = c;
        p += 2;
    } else {
        while (p < L && nd < 9 && (c = char_at(p)) >= '0' && c <= '9') {
            num = num * 10 + (uint8_t)(c - '0');
            nd++;
            p++;
        }
        if (nd && p + 1 < L && char_at(p) == '.' && char_at(p + 1) == ' ') {
            mark_ch = '.';
            p += 2;
        }
    }
    if (!mark_ch || gs < p) {
        insert_bytes("\n");
        return;
    }
    q = line_end(p);
    if (q == p && gs == p) {
        edit_delete(ls, gs - ls);
        return;
    }
    insert_bytes("\n");
    for (k = 0; k < ind; k++) insert_bytes(" ");
    t = tmp;
    if (mark_ch == '.') {
        t = put_u32(t, num + 1);
        *t++ = '.';
    } else {
        *t++ = (char)mark_ch;
    }
    *t++ = ' ';
    *t = 0;
    insert_bytes(tmp);
}

/* ---- Clipboard ------------------------------------------------------------ */
/* Copy logical [a, b) of the text to far address dst (handles the gap). */
static void copy_out(uint32_t a, uint32_t b, uint32_t dst)
{
    uint32_t n;
    if (a < gs) {
        n = (b < gs ? b : gs) - a;
        lcopy(BUF_BASE + a, dst, (size_t)n);
        dst += n;
        a += n;
    }
    if (a < b) lcopy(BUF_BASE + a + (ge - gs), dst, (size_t)(b - a));
}

/* The selection, or the cursor's whole line when nothing is selected. */
static uint8_t clip_range(uint32_t *a, uint32_t *b)
{
    sel_range(a, b);
    if (*a == END_POS) {
        *a = line_start(gs);
        *b = line_end(gs);
        if (*b < text_len()) (*b)++;
        if (*a == *b) return 0;
    }
    if (*b - *a > CLIP_SIZE) {
        set_msg("CLIPBOARD FULL");
        return 0;
    }
    return 1;
}

static void do_copy(uint8_t cut)
{
    uint32_t a, b;
    char *p;
    if (!clip_range(&a, &b)) return;
    copy_out(a, b, CLIP_BASE);
    clip_len = b - a;
    mark = NO_MARK;
    if (cut) {
        undo_group();
        edit_delete(a, clip_len);
    }
    p = put_str(msg, cut ? "CUT " : "COPIED ");
    p = put_u32(p, clip_len);
    put_str(p, " CHARS")[0] = 0;
}

static void do_paste(void)
{
    if (!clip_len) {
        set_msg("CLIPBOARD EMPTY");
        return;
    }
    undo_group();
    if (mark != NO_MARK) delete_selection();
    edit_insert(gs, CLIP_BASE, clip_len);
}

HI_CODE
/* ---- Find & replace --------------------------------------------------------- */
static uint8_t fold(uint8_t c) { return (c >= 'A' && c <= 'Z') ? (uint8_t)(c | 0x20) : c; }

/* First match of find_text (case-insensitive) in [from, to), or END_POS. */
static uint32_t find_in(uint32_t from, uint32_t to)
{
    uint8_t n = (uint8_t)strlen(find_text), j, f0;
    uint32_t p;
    if (!n || to < n) return END_POS;
    f0 = fold((uint8_t)find_text[0]);
    for (p = from; p + n <= to; p++) {
        if (fold(char_at(p)) != f0) continue;
        for (j = 1; j < n; j++)
            if (fold(char_at(p + j)) != fold((uint8_t)find_text[j])) break;
        if (j == n) return p;
    }
    return END_POS;
}

static void select_match(uint32_t p)
{
    mark = p;
    mark_mode = 0;
    gap_to(p + strlen(find_text));
}

static void find_next(void)
{
    uint32_t p, L = text_len();
    char *m;
    if (!find_text[0]) return;
    p = find_in(gs, L);
    if (p == END_POS) {
        p = find_in(0, L);
        if (p != END_POS) set_msg("FOUND (WRAPPED TO TOP)");
    }
    if (p == END_POS) {
        m = put_str(msg, "NOT FOUND: ");
        put_str(m, find_text)[0] = 0;
        msg[sizeof(msg) - 1] = 0;
        return;
    }
    select_match(p);
    if (!msg[0]) set_msg("FOUND: CTRL+N NEXT, CTRL+E REPLACE");
}

static void do_find(void)
{
    if (!prompt("FIND: ", find_text, sizeof(find_text))) return;
    if (mark != NO_MARK && mark < gs) gap_to(mark); /* search from the selection start */
    mark = NO_MARK;
    find_next();
}

/* Replace through the whole document from the top. Each match: Y replaces,
 * N skips, A replaces this and every later one, ESC stops. One undo step. */
static void do_replace(void)
{
    uint32_t p, from = 0, cnt = 0;
    uint8_t fl, rl, all = 0, k;
    char *m;
    if (!prompt("REPLACE: ", find_text, sizeof(find_text)) || !find_text[0]) return;
    if (!prompt("WITH: ", repl_text, sizeof(repl_text))) return;
    fl = (uint8_t)strlen(find_text);
    rl = (uint8_t)strlen(repl_text);
    undo_group();
    for (;;) {
        p = find_in(from, text_len());
        if (p == END_POS) break;
        select_match(p);
        if (!all) {
            set_msg("REPLACE? Y=YES N=NO A=ALL ESC=STOP");
            redraw();
            do {
                k = fold(wait_key());
            } while (k != 'y' && k != 'n' && k != 'a' && k != 0x1B && k != 0x03);
            if (k == 0x1B || k == 0x03) break;
            if (k == 'n') {
                from = p + fl;
                continue;
            }
            if (k == 'a') all = 1;
        }
        mark = NO_MARK;
        edit_delete(p, fl);
        if (rl) edit_insert(p, (uint32_t)repl_text, rl);
        from = p + rl;
        cnt++;
    }
    mark = NO_MARK;
    m = put_str(msg, "REPLACED ");
    m = put_u32(m, cnt);
    put_str(m, cnt == 1 ? " MATCH" : " MATCHES")[0] = 0;
}

/* The go-to, outline and help code runs from $A000+ (see mm.h HI_CODE). */
/* ---- Go to line --------------------------------------------------------------- */
static void do_goto(void)
{
    uint16_t n = 0;
    char *s;
    numbuf[0] = 0;
    if (!prompt(cols == 80 ? "GO TO LINE ($ = END): " : "GO TO LINE ($=END): ", numbuf, 6)) return;
    mark = NO_MARK;
    if (numbuf[0] == '$') {
        gap_to(text_len());
        return;
    }
    for (s = numbuf; *s >= '0' && *s <= '9'; s++) n = (uint16_t)(n * 10 + (*s - '0'));
    if (!n) return;
    gap_to(pos_of_line(n));
    top = row_start(gs);
}

/* ---- Heading outline ------------------------------------------------------------ */
#define MAX_HEADS 96
/* Each entry in far memory at HEAD_BASE: 4-byte position + 1-byte level. */
static uint32_t hp;
static uint8_t hl;
static void head_put(uint8_t i) { lcopy((uint32_t)&hp, HEAD_BASE + i * 5U, 4); lpoke(HEAD_BASE + i * 5U + 4, hl); }
static void head_get(uint8_t i) { lcopy(HEAD_BASE + i * 5U, (uint32_t)&hp, 4); hl = lpeek(HEAD_BASE + i * 5U + 4); }

static uint8_t scan_headings(void)
{
    uint32_t p = 0, L = text_len();
    uint8_t n = 0, lv;
    while (p < L && n < MAX_HEADS) {
        lv = 0;
        while (p + lv < L && lv < 7 && char_at(p + lv) == '#') lv++;
        if (lv >= 1 && lv <= 6 && p + lv < L && char_at(p + lv) == ' ') {
            hp = p;
            hl = lv;
            head_put(n);
            n++;
        }
        p = line_end(p) + 1;
    }
    return n;
}

static void do_outline(void)
{
    uint8_t n = scan_headings(), sel = 0, first = 0, y, i, x, k, c;
    uint32_t p, L = text_len();
    uint8_t *d;
    if (!n) {
        set_msg("NO HEADINGS (# TITLE) FOUND");
        return;
    }
    for (i = 0; i < n; i++) {
        head_get(i);
        if (hp <= gs) sel = i;
    }
    for (;;) {
        if (sel < first) first = sel;
        if (sel >= first + TEXT_ROWS - 1) first = (uint8_t)(sel - (TEXT_ROWS - 2));
        clear_rows(TEXT_TOP, STATUS_ROW);
        draw_text_at(1, TEXT_TOP, "HEADING OUTLINE", 0);
        row_colour(TEXT_TOP, COL_HEAD);
        for (y = 1; y < TEXT_ROWS && first + y - 1 < n; y++) {
            i = (uint8_t)(first + y - 1);
            d = SCREEN + row_off[y + TEXT_TOP];
            head_get(i);
            x = (uint8_t)(1 + (hl - 1) * 2);
            p = hp;
            while (p < L && x < cols - 1 && (c = char_at(p)) != '\n') {
                d[x++] = (c < 32 || c > 126) ? ' ' : c;
                p++;
            }
            if (i == sel)
                for (x = 0; x < cols; x++) d[x] |= 0x80;
        }
        status_line(cols == 80 ? " UP/DOWN choose  RETURN jump  ESC back" : " UP/DOWN  RETURN jump  ESC back");
        k = wait_key();
        if (k == 0x91 && sel) sel--;
        else if (k == 0x11 && sel + 1 < n) sel++;
        else if (k == 0x0D) {
            mark = NO_MARK;
            head_get(sel);
            gap_to(hp);
            top = row_start(gs);
            return;
        } else if (k == 0x1B || k == 0x03) return;
    }
}

/* ---- v1.03: SHIFT + cursor keys select ----------------------------------
 * The MEGA65 sends the C65 cursor left / up keys as right SHIFT + cursor
 * right / down (User's Guide keyboard appendix), so the typing queue gives
 * $9D / $91 for plain LEFT / UP with the right SHIFT bit ($02) set in
 * MODKEY ($D60A), and also $9D / $91 for SHIFT + RIGHT / DOWN. Checked in
 * Xemu (tests/xemu/v103_test.py), MODKEY low bits per event:
 *   LEFT $9D/$02  SHIFT+LEFT $9D/$03  RIGHT $1D/$00  SHIFT+RIGHT $9D/$01
 *   UP   $91/$02  SHIFT+UP   $91/$03  DOWN  $11/$00  SHIFT+DOWN  $91/$01
 * $D60F bit 0 / 1 is set while the C65 left / up key itself is down, and
 * the matrix ($D614 = 0, $D613 bit 2 / 7 clear) while cursor right / down
 * (or left / up) is down, which tells right SHIFT + RIGHT / DOWN from a
 * plain LEFT / UP when the event has only the right SHIFT bit.
 * Returns the cursor key to run: SHIFT starts a selection at the cursor
 * (or keeps extending one); without SHIFT the keys clear a selection,
 * except one set with Mark (MEGA+K), which they extend as before. */
__attribute__((noinline)) static uint8_t shift_sel(uint8_t k)
{
    uint8_t m = key_mod & 3, h = k == 0x9D, sel, fwd;
    if (k == 0x1D || k == 0x11) {
        sel = m != 0;
    } else if (h || k == 0x91) {
        POKE(0xD614, 0);
        fwd = !(PEEK(0xD60F) & (h ? 1 : 2)) && !(PEEK(0xD613) & (h ? 0x04 : 0x80));
        sel = 1;
        if (m == 1) fwd = 1;                     /* left SHIFT + RIGHT / DOWN */
        else if (m == 2) sel = fwd && (PEEK(0xD611) & 2); /* right SHIFT + RIGHT / DOWN, else plain */
        else if (m != 3) sel = 0;
        if (sel && fwd) k = h ? 0x1D : 0x11;
    } else {
        return k;
    }
    if (sel) {
        if (mark == NO_MARK) {
            mark = gs;
            mark_mode = 0;
        }
    } else if (!mark_mode) {
        mark = NO_MARK;
    }
    return k;
}

/* v1.03: MEGA+key shortcuts for the Format menu (MEGA+B / MEGA+I bold and
 * italic are in do_key). MEGA+1/2/3 give $81/$95/$96, MEGA+T/M/J/S give
 * $D4/$CD/$CA/$D3; MEGA+* + @ - give the plain character with the MEGA
 * bit ($08) in MODKEY. Returns the CMD_* or 0. */
/* v1.04: MEGA+5 ($98, matrix_to_ascii.vhdl MEGA table) = Task item */
static const uint8_t fmt_keys[] = {0x81, 0x95, 0x96, 0xD4, 0xCD, '*', '+', '@', 0xCA, 0xD3, '-', 0x98};
static const uint8_t fmt_cmds[] = {CMD_H1, CMD_H2, CMD_H3, CMD_CODE, CMD_BLOCK, CMD_BULLET,
                                   CMD_NUM, CMD_QUOTE, CMD_LINK, CMD_IMAGE, CMD_HR, CMD_TASK};
__attribute__((noinline)) static uint8_t fmt_key(uint8_t k)
{
    uint8_t i;
    if (key_mod & 0x08)
        for (i = 0; i < sizeof(fmt_keys); i++)
            if (fmt_keys[i] == k) return fmt_cmds[i];
    return 0;
}

#pragma clang section text="" rodata=""
void set_columns(uint8_t c)
{
    set_mode(c);
    set_msg(cols == 80 ? "80 COLUMNS" : "40 COLUMNS");
    dr_ok = 0;
    redraw();
}

void after_load(void)
{
    recover_mark_clean();
    top = 0;
    mark = NO_MARK;
    undo_clear();
    wc_invalidate();
}

/* Wait for one video frame, but never spin forever if $D012 is stuck. */
static void wait_exit_frame(void)
{
    uint16_t guard = 0;
    while (lpeek(0x0FFD3012UL) != 0x40 && ++guard) {}
    guard = 0;
    while (lpeek(0x0FFD3012UL) == 0x40 && ++guard) {}
}

/* Leave the editor and return to BASIC 65 READY. Must stay in the low
 * region: basic_leave() maps the KERNAL/BASIC ROM at $A000-$CFFF, so this
 * code cannot live in HI_CODE. */
void basic_exit(void)
{
    uint8_t n;
    irq_off();
    /* Hold here until the quit key is released. A press still down when
     * BASIC returns is typed again under READY. */
    for (n = 0; n < 40; n++) {
        flush_keys();
        wait_exit_frame();
    }
    flush_keys();
    basic_leave();
    exit(0);
}

/* ESC, RUN/STOP or CTRL+Q: clear a selection first; quit at once if saved,
 * else ask once more. */
static void try_quit(void)
{
    if (mark != NO_MARK) {
        mark = NO_MARK;
        return;
    }
    if (!ask_unsaved()) return;
    recover_mark_clean();
    basic_exit();
}

/* MEGA+Q and File > Quit always confirm, even when the document is clean. */
static void try_quit_confirm(void)
{
    if (!ask_quit_confirm()) return;
    recover_mark_clean();
    basic_exit();
}

void save_document(void)
{
    if (cur_dev == 0) {
        ovl_load(OV_X);
        if (!files_ov(1)) return;
    }
    if (cur_dev == 1) sd_save(); else floppy_save();
}

static void save_cur(void)
{
    save_document();
}

static void ui(void) { ovl_load(OV_UI); }

/* ---- Commands (keys and menu items) ----------------------------------------- */

static void do_key(uint8_t k)
{
    uint8_t i;
    if (k < 32 || k > 126) undo_break();
    switch (k) {
    case 0x1D: if (gs < text_len()) gap_to(gs + 1); break;   /* right */
    case 0x9D: if (gs > 0) gap_to(gs - 1); break;            /* left */
    case 0x11: cursor_down(); break;                         /* down */
    case 0x91: cursor_up(); break;                           /* up */
    case 0x13: gap_to(line_start(gs)); break;                /* HOME */
    case 0x93: gap_to(0); break;                             /* CLR */
    case 0x14: backspace(); break;                           /* DEL */
    case 0x94: delete_forward(); break;                      /* INST */
    case 0x0D: do_return(); break;                           /* RETURN */
    case 0x09:                                               /* TAB */
        undo_group();
        for (i = 0; i < TAB_WIDTH; i++) insert_bytes(" ");
        break;
    case 0xF1: case 0xF2: case 0x01: case 0xC1: ui(); help_ov(0); break;
    case 0xF7: case 0xF8: case 0x17: case 0x97: case 0xD7:
        set_columns(cols == 80 ? 40 : 80); break;
    case 0xF3: case 0x04: case 0xC4: floppy_save(); break;
    case 0xF4: case 0x0C: case 0xCC: floppy_load(); break;
    case 0xF5: case 0x02: sd_save(); break;
    case 0xF6: case 0x12: case 0xD2: sd_load(); break;
    case 0x1A: case 0xDA:                                    /* undo */
        mark = NO_MARK;
        if (!undo_do()) set_msg("NOTHING TO UNDO");
        break;
    case 0x19: case 0xD9:                                    /* redo */
        mark = NO_MARK;
        if (!redo_do()) set_msg("NOTHING TO REDO");
        break;
    case 0x0B: case 0xCB:                                    /* mark */
        if (mark == NO_MARK) {
            mark = gs;
            mark_mode = 1;
            set_msg("MARK SET: MOVE, THEN CTRL+C/X");
        } else {
            mark = NO_MARK;
        }
        break;
    case 0xC3: do_copy(0); break;                            /* copy */
    case 0x18: case 0xD8: do_copy(1); break;                 /* cut */
    case 0x16: case 0xD6: do_paste(); break;                 /* paste */
    case 0x06: case 0xC6: do_find(); break;
    case 0x0E: case 0xCE: if (find_text[0]) find_next(); else do_find(); break;
    case 0x05: case 0x08: case 0xC5: case 0xC8: do_replace(); break;
    case 0x07: case 0xC7: do_goto(); break;
    case 0x0F: case 0xCF: do_outline(); break;
    case 0x1B: try_quit(); break;
    case 0xD1: try_quit_confirm(); break;
    case 0x10: case 0xD0: dr_arm = 0; k = menu_run(0, 0); if (k) { sound(0); do_key(k); } break;
    case 0x15: case 0xD5: preview(); flush_keys(); break;
    case 0xC2: format_cmd(CMD_BOLD); break;
    case 0xC9: format_cmd(CMD_ITAL); break;
    case CMD_PREFS: ui(); prefs_ov(0); apply_theme(prefs.theme); set_mode(cols); break;
    case CMD_THEME:
        prefs.theme = (uint8_t)((prefs.theme + 1) % NTHEMES);
        apply_theme(prefs.theme);
        set_mode(cols);
        break;
    case CMD_ABOUT: ui(); help_ov(1); break;
    case CMD_SAVE: save_cur(); break;
    case CMD_SAVEAS: ovl_load(OV_X); if (files_ov(1)) save_cur(); break;
    case CMD_OPEN:
        if (!ask_unsaved()) break;
        ovl_load(OV_X);
        if (files_ov(0)) { if (cur_dev == 1) sd_load(); else floppy_load(); }
        break;
    case CMD_NEW:
        if (!ask_unsaved()) break;
        buf_reset();
        cur_line = 1;
        dirty = 0;
        after_load();
        strcpy(cur_name, "UNTITLED.MD");
        cur_dev = 0;
        set_msg("NEW DOCUMENT");
        break;
    case CMD_HR: case CMD_TASK: format_cmd(k); break;
    default:
        if (k >= CMD_H1 && k <= CMD_IMAGE) format_cmd(k);
        else if (k >= 32 && k <= 126) { type_char(k); sound(1); }
        break;
    }
}

/* Mouse click in the text area: put the cursor under the pointer. */
static void click_text(uint8_t row, uint8_t col)
{
    uint32_t r = top, n, lim;
    uint8_t y;
    for (y = TEXT_TOP; y < row; y++) {
        n = next_row(r);
        if (n == END_POS) break;
        r = n;
    }
    lim = row_limit(r);
    mark = NO_MARK;
    gap_to(r + (col < lim ? col : lim));
}

static void mouse_click(void)
{
    uint8_t row = (uint8_t)(mouse_y >> 3), col = (uint8_t)(mouse_x / (cols == 80 ? 4 : 8)), k, m;
    if (row == 0) {
        m = menu_at(col);
        if (m != 0xFF && (k = menu_run(m, 1)) != 0) do_key(k);
    } else if (row < STATUS_ROW) {
        click_text(row, col < gut ? 0 : (uint8_t)(col - gut));
    }
}


#ifdef MM_BENCH
/* Test-only typing benchmark (tests/xemu/bench_typing.py), compiled only
 * with MM_CFLAGS=-DMM_BENCH, never in a release build. The test pokes the
 * key into bench_k and the count into bench_n; the editor then types the
 * keys through the same path as the main loop (do_key, then redraw) with
 * sounds off, and counts video frames ($D7FA CPU:FRAMECOUNT) in
 * bench_frames. */
volatile uint8_t bench_n, bench_k;
volatile uint16_t bench_frames;
static void bench(void)
{
    uint8_t f, n = bench_n, snd = prefs.sound;
    uint16_t t = 0;
    prefs.sound = 0;
    while (n--) {
        f = PEEK(0xD7FA);
        msg[0] = 0;
        dr_arm = dr_ok;
        dr_ok = 0;
        dr_keep = 0;
        do_key(bench_k);
        dr_ok = dr_keep ? dr_arm : 0;
        while (!redraw()) ;
        t += (uint8_t)(PEEK(0xD7FA) - f);
    }
    prefs.sound = snd;
    bench_frames = t;
    bench_n = 0;
}
#endif

/* ---- Main loop -------------------------------------------------------------- */
int main(void)
{
    uint8_t k, mod, caps_last, caps_now, need_redraw = 0;

    uint8_t min_last = 0xFF, idle = 0;
    extern char __hi_end[], __data_start[], __data_load_start[], __data_size[];
    irq_off();
    boot_save(); /* CHARPTR + CPU speed, before prefs_load / video_init */
    /* ld/link.ld puts .data at $1600 (VMA) but the llvm-mos Commodore
     * start-up code never copies it there (it expects .data inside the
     * loaded PRG), so copy the initial values from the PRG image here. */
    memcpy(__data_start, __data_load_start, (uint16_t)__data_size);
    /* The overlay/font store (compressed at $B800 in the PRG) goes to bank 1
     * first. The magic "MMZ" is there only straight after a LOAD: a second
     * RUN (or SYS) without reloading must not unpack again, because the
     * window ($B800-$CFFF) then holds the last overlay (packstore.py checks
     * that no overlay starts with the magic). */
    if (__hi_end[0] == 'M' && __hi_end[1] == 'M' && __hi_end[2] == 'Z') {
        store_unpack();
        __hi_end[0] = 0;
    }
    prefs_load();
    apply_theme(prefs.theme);
    video_init();
    flush_keys();
    buf_reset();
    undo_clear();
    caps_last = PEEK(0xD611) & 0x40;
    if (!caps_last) set_mode(40);
    if (prefs.splash) { ui(); splash_ov(0); }
    if (lpeek(RECOVER_HDR) == 'M' && lpeek(RECOVER_HDR + 1) == 'M' && lpeek(RECOVER_HDR + 2) == 'R'
        && lpeek(RECOVER_HDR + 3) == '1' && lpeek(RECOVER_HDR + 8) == 1) {
        uint32_t L;
        lcopy(RECOVER_HDR + 4, (uint32_t)&L, 4);
        ui();
        if (L && L < BUF_SIZE - 0x100 && recover_ov()) {
            lcopy(RECOVER_TXT, BUF_BASE, (uint16_t)(L > 0xFFFF ? 0xFFFF : L));
            if (L > 0xFFFF) lcopy(RECOVER_TXT + 0xFFFF, BUF_BASE + 0xFFFF, (uint16_t)(L - 0xFFFF));
            gs = L;
            cache_flush();
            gap_to(0);
            cur_line = 1;
            dirty = 1;
            set_msg("RECOVERED, SAVE IT SOON");
        } else {
            recover_mark_clean();
        }
    }
    if (!msg[0]) set_msg("CTRL+P = MENU, CTRL+A = HELP");
    set_mode(cols);
    editor_refresh();

    for (;;) {
        /* CAPS LOCK as the 40/80 key, like the C128 core for the MEGA65:
         * the key's position sets the mode (down = 80, up = 40). */
        caps_now = PEEK(0xD611) & 0x40;
        if (caps_now != caps_last) {
            caps_last = caps_now;
            set_columns(caps_now ? 80 : 40);
        }

        k = get_key();
        if (!k) {
#ifdef MM_BENCH
            if (bench_n) { bench(); continue; }
#endif
            if (mouse_poll()) {
                /* A click is not a key. Leave a save error on the status
                 * bar until the next real key, so a failed SD Save As
                 * cannot vanish before it can be read. */
                dr_ok = dr_arm = 0;
                mouse_click();
                dr_ok = 0;
                need_redraw = 1;
            }
            /* Redraw only when the typing queue is empty, so fast typing is
             * not lost; then use idle time for the word count. */
            if (need_redraw) {
                need_redraw = !redraw();
            } else if (wc_step()) {
                draw_status();
            } else if (!++idle && rtc_bcd(1) != min_last) {
                /* about once a minute: clock and autosave */
                min_last = rtc_bcd(1);
                autosave_tick();
                draw_status();
            }
            continue;
        }
        need_redraw = 1;
        dr_arm = dr_ok;          /* v1.04 M3: only an eligible edit keeps it */
        dr_ok = 0;
        dr_keep = 0;
        if (mouse_on) {          /* typing hides the mouse pointer */
            mouse_on = 0;
            spr_pointer(0, 0, 0);
        }
        mod = PEEK(0xD611);
        /* Codes shared by a CTRL letter and another key: the CTRL bit in
         * $D611 tells them apart. CTRL+Q = cursor down ($11), CTRL+C =
         * RUN/STOP ($03). RUN/STOP alone quits (Xemu ESC may arrive so). */
        if (mod & 0x04) {
            if (k == 0x11) k = 0x1B;
            else if (k == 0x03) k = 0xC3; /* copy, same as MEGA+C */
        }
        if (k == 0x03) k = 0x1B;
        if (k != 0x14) bs_chain = 0;
        msg[0] = 0;

        /* CAPS LOCK upper-cases letters in the typing queue; undo that so
         * the key can act only as 40/80. SHIFT still gives capitals. */
        if ((mod & 0x40) && !(mod & 0x03) && k >= 'A' && k <= 'Z') k = (uint8_t)(k + 32);

        /* MEGA+cursor keys: word left/right, top/bottom of the document */
        if ((key_mod & 0x08) && (k == 0xED || k == 0xEE)) {
            undo_break();
            ctrl_move(k, key_mod & 0x03);
            continue;
        }
        if ((mod = fmt_key(k)) != 0) {  /* v1.03: MEGA+key Format shortcuts */
            undo_break();
            format_cmd(mod);
            continue;
        }
        k = shift_sel(k);               /* v1.03: SHIFT + cursor keys select */
        if ((k >= CMD_FIRST && k <= CMD_LAST) || (k >= CMD_TASK && k <= CMD_HR)) continue; /* menu-only codes */
        do_key(k);
        /* only an eligible edit keeps the recorded row; any other key (a
         * window, menu or overlay may have drawn over the text and even
         * run a full redraw of its own before drawing more) makes the
         * next redraw a full one */
        dr_ok = dr_keep ? dr_arm : 0;
    }
    return 0;
}

/*
 * MEGA#Markdown v1.0 - the editor: display, cursor, lists, selection and
 * clipboard, undo/redo keys, find & replace, go to line, heading outline,
 * status bar and the main loop.
 * Copyright (c) 2027 retroCombs Media, LLC. MIT License (see LICENSE).
 */
#include "mm.h"

uint32_t top = 0;            /* logical position of the first shown row */
uint32_t mark = NO_MARK;     /* selection anchor (the cursor is the other end) */
static uint32_t clip_len = 0;
static uint8_t quit_armed = 0, bs_chain = 0;
static char find_text[32], repl_text[32], numbuf[8];

/* ---- Rows (soft word wrap at the screen width) ------------------------ */
/* Start of the display row after the one starting at p, or END_POS when
 * the row runs to the end of the text. A row breaks after the last space
 * that fits; only a word longer than the screen width is cut. */
static uint8_t rowbuf[82];
static uint32_t next_row(uint32_t p)
{
    uint32_t L = text_len(), left;
    uint8_t i, n, c, last = 0xFF;
    if (p >= L) return END_POS;
    left = L - p;
    n = (left > cols) ? (uint8_t)(cols + 1) : (uint8_t)left;
    buf_read(p, rowbuf, n); /* one DMA read instead of a char_at per column */
    for (i = 0; i < n && i < cols; i++) {
        c = rowbuf[i];
        if (c == '\n') return p + i + 1;
        if (c == ' ') last = i;
    }
    if (n < cols) return END_POS;     /* the text ends inside this row */
    if (n == cols) return p + cols;   /* exactly full last row: cursor goes below */
    if (rowbuf[cols] == '\n') return p + cols; /* full row, newline follows */
    if (last == 0xFF) return p + cols;          /* one long word: hard break */
    return p + last + 1;
}

static uint32_t row_start(uint32_t p)
{
    uint32_t r = line_start(p), n;
    for (;;) {
        n = next_row(r);
        if (n == END_POS || n > p) return r;
        r = n;
    }
}

/* Highest cursor column in the row starting at r (never underflows). */
static uint32_t row_limit(uint32_t r)
{
    uint32_t n = next_row(r), L = text_len();
    if (n == END_POS) return L > r ? L - r : 0;
    return n > r ? n - r - 1 : 0;
}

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

/* ---- Status bar ------------------------------------------------------- */
static void draw_status(void)
{
    char line[100];
    char *p = line;
    uint32_t col = gs - line_start(gs) + 1;
    p = put_str(p, " ");
    if (cols == 80) p = put_str(p, "MEGA#Markdown " MM_VERSION "  ");
    /* At 40 columns a message replaces the whole bar (messages are kept to
     * 38 characters), so it is never cut off. */
    if (cols == 80 || !msg[0]) {
        p = put_str(p, FILE_NAME);
        p = put_str(p, dirty ? "* " : "  ");
    }
    if (msg[0]) {
        p = put_str(p, msg);
    } else if (cols == 80) {
        p = put_str(p, "Ln ");
        p = put_u32(p, cur_line);
        p = put_str(p, " Col ");
        p = put_u32(p, col);
        p = put_str(p, "  ");
        p = put_u32(p, wc_words);
        p = put_str(p, wc_ready ? " words  " : "~words  ");
        p = put_u32(p, text_len());
        p = put_str(p, " chars");
        if (mark != NO_MARK) p = put_str(p, "  SEL");
        p = put_str(p, "  80c");
    } else {
        p = put_str(p, "L");
        p = put_u32(p, cur_line);
        p = put_str(p, ":");
        p = put_u32(p, col);
        p = put_str(p, " W");
        p = put_u32(p, wc_words);
        p = put_str(p, wc_ready ? " C" : "~C");
        p = put_u32(p, text_len());
        if (mark != NO_MARK) p = put_str(p, " SEL");
    }
    *p = 0;
    status_line(line);
}

/* ---- Redraw ------------------------------------------------------------ */
static void sel_range(uint32_t *a, uint32_t *b)
{
    if (mark == NO_MARK || mark == gs) { *a = *b = END_POS; return; }
    if (mark > text_len()) mark = text_len();
    if (mark < gs) { *a = mark; *b = gs; } else { *a = gs; *b = mark; }
}

/* Returns 0 if it stopped early because a key arrived (the hardware typing
 * queue holds only a few keys, so keys come first; the main loop redraws
 * again once the queue is empty). */
static uint8_t redraw(void)
{
    uint32_t r, L = text_len(), p, n, lim, s0, s1;
    uint8_t y, i, c, a, b;
    uint8_t *d;
    keep_cursor_visible();
    sel_range(&s0, &s1);
    r = top;
    for (y = 0; y < TEXT_ROWS; y++) {
        if (PEEK(0xD610)) return 0;
        d = SCREEN + (uint16_t)y * cols;
        i = 0;
        a = b = 0;
        if (r != END_POS) {
            n = next_row(r);
            lim = (n == END_POS) ? L : n;
            for (p = r; p < lim && i < cols; p++) {
                c = char_at(p);
                if (c == '\n') break;
                if (c < 32 || c > 126) c = ' ';
                if (p == gs) c |= 0x80;
                if (p >= s0 && p < s1) {
                    c |= 0x80;
                    if (b == 0) a = i;
                    b = i + 1;
                }
                d[i++] = c;
            }
            if (i < cols && p == gs && (p < lim || n == END_POS)) d[i++] = ' ' | 0x80;
            r = n;
        }
        while (i < cols) d[i++] = ' ';
        row_colour(y, COL_TEXT);
        if (b) lfill(COLRAM + (uint32_t)y * cols + a, COL_SEL, b - a);
    }
    draw_status();
    return 1;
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
    if (mark != NO_MARK) {
        undo_group();
        delete_selection();
    }
    edit_insert_char(c);
}

static void backspace(void)
{
    if (mark != NO_MARK) {
        undo_group();
        delete_selection();
        return;
    }
    if (gs == 0) return;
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
        set_msg("TOO BIG FOR CLIPBOARD (12KB)");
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
        clear_rows(0, TEXT_ROWS);
        draw_text_at(1, 0, "HEADING OUTLINE", 0);
        row_colour(0, COL_HEAD);
        for (y = 1; y < TEXT_ROWS && first + y - 1 < n; y++) {
            i = (uint8_t)(first + y - 1);
            d = SCREEN + (uint16_t)y * cols;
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

/* ---- Help -------------------------------------------------------------------- */
static const char *const help1[] = {
    "MEGA#Markdown " MM_VERSION,
    "(c) 2027 retroCombs Media, LLC  MIT",
    "Built with AI help. paypal.me/stevencombs",
    "",
    "CAPS LOCK down=80 col, up=40 col",
    "CTRL+W / MEGA+4 / F7  switch 80/40",
    "CTRL+A / F1  this help (2 pages)",
    "CTRL+D / F3  save floppy (unit 8)",
    "CTRL+L / F4  load floppy (unit 8)",
    "CTRL+B / F5  save SD   CTRL+R / F6 load",
    "ESC / CTRL+Q  quit (twice if unsaved)",
    "",
    "CTRL+Z / MEGA+Z  undo (20 steps)",
    "CTRL+Y / MEGA+Y  redo",
    "CTRL+K / MEGA+K  mark: start selection",
    "  (move the cursor; ESC clears it)",
    "CTRL+C / MEGA+C  copy (no mark: line)",
    "CTRL+X / MEGA+X  cut  (no mark: line)",
    "CTRL+V / MEGA+V  paste",
    "",
    "Any key: next page",
    0};
static const char *const help2[] = {
    "CTRL+F / MEGA+F  find (any case)",
    "CTRL+N / MEGA+N  find next",
    "CTRL+E / MEGA+E  replace: Y/N/A/ESC",
    "CTRL+G / MEGA+G  go to line ($=end)",
    "CTRL+O / MEGA+O  heading outline",
    "",
    "Cursor keys move   HOME line start",
    "CLR (SHIFT+HOME)  top of document",
    "DEL backspace   INST delete right",
    "RETURN new line   TAB 4 spaces",
    "* - + or 1. list: RETURN adds the",
    "  next marker; RETURN on an empty",
    "  marker ends the list",
    "",
    "File: NOTES.MD (SD: make it 64KB)",
    "Status: line:col, words, chars",
    "",
    "Any key: back to the text",
    0};

static void show_page(const char *const *t)
{
    uint8_t y;
    clear_rows(0, TEXT_ROWS);
    for (y = 0; t[y]; y++) draw_text_at(1, (uint8_t)(y + 1), t[y], 0);
    row_colour(1, COL_HEAD);
    wait_key();
}

static void show_help(void)
{
    msg[0] = 0;
    draw_status();
    show_page(help1);
    show_page(help2);
}

static void set_columns(uint8_t c)
{
    set_mode(c);
    set_msg(cols == 80 ? "80 COLUMNS" : "40 COLUMNS");
    redraw();
}

void after_load(void)
{
    top = 0;
    mark = NO_MARK;
    undo_clear();
    wc_invalidate();
}

/* ESC, RUN/STOP or CTRL+Q: clear a selection first; quit at once if saved,
 * else ask once more. */
static void try_quit(void)
{
    if (mark != NO_MARK) {
        mark = NO_MARK;
        return;
    }
    if (quit_armed || !dirty) system_reset();
    quit_armed = 1;
    set_msg("UNSAVED! ESC OR CTRL+Q AGAIN TO QUIT");
}

/* ---- Main loop -------------------------------------------------------------- */
int main(void)
{
    uint8_t k, mod, caps_last, caps_now, i, need_redraw = 0;

    irq_off();
    video_init();
    flush_keys();
    buf_reset();
    undo_clear();
    set_msg("CTRL+A OR F1 = HELP");
    caps_last = PEEK(0xD611) & 0x40;
    if (!caps_last) set_mode(40);
    redraw();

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
            /* Redraw only when the typing queue is empty, so fast typing is
             * not lost; then use idle time for the word count. */
            if (need_redraw) {
                need_redraw = !redraw();
            } else if (wc_step()) {
                draw_status();
            }
            continue;
        }
        need_redraw = 1;
        mod = PEEK(0xD611);
        /* Codes shared by a CTRL letter and another key: the CTRL bit in
         * $D611 tells them apart. CTRL+Q = cursor down ($11), CTRL+C =
         * RUN/STOP ($03). RUN/STOP alone quits (Xemu ESC may arrive so). */
        if (mod & 0x04) {
            if (k == 0x11) k = 0x1B;
            else if (k == 0x03) k = 0xC3; /* copy, same as MEGA+C */
        }
        if (k == 0x03) k = 0x1B;
        if (k != 0x1B) quit_armed = 0;
        if (k != 0x14) bs_chain = 0;
        msg[0] = 0;

        /* CAPS LOCK upper-cases letters in the typing queue; undo that so
         * the key can act only as 40/80. SHIFT still gives capitals. */
        if ((mod & 0x40) && !(mod & 0x03) && k >= 'A' && k <= 'Z') k = (uint8_t)(k + 32);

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
        case 0xF1: case 0xF2: case 0x01: show_help(); break;
        case 0xF7: case 0xF8: case 0x17: case 0x97:
            set_columns(cols == 80 ? 40 : 80); break;
        case 0xF3: case 0x04: floppy_save(); break;
        case 0xF4: case 0x0C: floppy_load(); break;
        case 0xF5: case 0x02: sd_save(); break;
        case 0xF6: case 0x12: sd_load(); break;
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
        default:
            if (k >= 32 && k <= 126) type_char(k);
            break;
        }
    }
    return 0;
}

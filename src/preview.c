/*
 * MEGA#Markdown v1.05 - Preview: the document rendered with colours, in 40
 * or 80 columns. Headings, bold, italic, inline code, fenced code blocks,
 * nested lists, block quotes, links, images (as [IMG: alt]) and rules.
 * Tables are not rendered (out of scope for v1.0).
 * Copyright (c) 2027 retroCombs Media, LLC. MIT License (see LICENSE).
 */
#include "mm.h"

/* Preview colours (C64/MEGA65 palette) on the classic blue background.
 * With the VIC-III attribute mode on (ATTR, $D031 bit 5, set in set_mode),
 * colour RAM bit 7 underlines the character. */
#define P_TEXT 1
#define P_H1 C_YELLOW
#define P_H2 C_ORANGE
#define P_H3 C_LBLUE
#define P_H4 C_GREEN
#define P_BOLD 10       /* light red */
#define P_ITAL 13       /* light green */
#define P_CODE 15       /* inline code: reversed light grey */
#define P_BLOCK 15      /* code block text */
#define P_BLOCKBAR 12   /* code block bar / fences: grey */
#define P_LINK (3 | 0x80) /* cyan, underlined */
#define P_IMG C_PURPLE
#define P_QUOTE 15
#define P_QBAR C_PURPLE
#define P_MARK C_YELLOW
#define P_DONE C_GREEN   /* v1.04: ticked task box */
#define P_RULE C_LBLUE
#define UNDERLINE 0x80

static uint8_t rb_c[80], rb_k[80], rlen, hang, maxlen;
static uint8_t counting, y, fence;
static uint16_t rowi, skip;
static uint32_t L;

static void flush(void)
{
    uint8_t *d;
    if (!counting && rowi >= skip && y < TEXT_ROWS) {
        d = SCREEN + row_off[y + TEXT_TOP];
        memcpy(d, rb_c, rlen);
        memset(d + rlen, ' ', cols - rlen);
        /* a DMA count of 0 means 64 KB: skip empty copies/fills */
        if (rlen) lcopy((uint32_t)rb_k, COLRAM + row_off[y + TEXT_TOP], rlen);
        if (rlen < cols) lfill(COLRAM + row_off[y + TEXT_TOP] + rlen, P_TEXT, cols - rlen);
        y++;
    }
    if (rlen > maxlen) maxlen = rlen;
    rowi++;
}

static void start_row(void)
{
    rlen = 0;
    while (rlen < hang) {
        rb_c[rlen] = ' ';
        rb_k[rlen] = P_TEXT;
        rlen++;
    }
}

/* Add one cell, wrapping at the last space when the row is full. */
static void emit(uint8_t ch, uint8_t col)
{
    uint8_t s, n;
    if (rlen >= cols) {
        if (ch == ' ') {
            flush();
            start_row();
            return;
        }
        s = rlen;
        while (s > hang && rb_c[s - 1] != ' ') s--;
        if (s > hang + 1) {
            n = (uint8_t)(rlen - s);
            rlen = (uint8_t)(s - 1);
            flush();
            memmove(rb_c + hang, rb_c + s, n);
            memmove(rb_k + hang, rb_k + s, n);
            rlen = (uint8_t)(hang + n);
        } else {
            flush();
            start_row();
        }
    }
    rb_c[rlen] = ch;
    rb_k[rlen] = col;
    rlen++;
}

static void emit_str(const char *s, uint8_t col)
{
    while (*s) emit((uint8_t)*s++, col);
}

static uint8_t is_fence(uint32_t p)
{
    return p + 2 < L && char_at(p) == '`' && char_at(p + 1) == '`' && char_at(p + 2) == '`';
}

/* The source line is read in windows of up to 512 bytes into the shared
 * scratch buffer (lb), so the parser works with 16-bit indexes. Inline
 * styles carry across windows; a link or image split by a window edge is
 * shown as plain text. */
#define LB_MAX 512
static uint8_t *const lb = scratch;
static uint16_t ln;
static uint8_t bold, ital, code;

static uint16_t find_ch(uint16_t i, uint8_t ch)
{
    while (i < ln && lb[i] != ch) i++;
    return i;
}

/* Inline Markdown in lb[q, ln) with base colour bc. */
static void inline_md(uint16_t q, uint8_t bc)
{
    uint8_t c, n, col;
    uint16_t a, b;
    while (q < ln) {
        c = lb[q];
        n = (q + 1 < ln) ? lb[q + 1] : 0;
        if (code) {
            if (c == '`') code = 0;
            else emit((uint8_t)(((c < 32 || c > 126) ? ' ' : c) | 0x80), P_CODE);
            q++;
            continue;
        }
        if (c == '`') { code = 1; q++; continue; }
        if (c == '\\' && n > 32) { emit(n, bc); q += 2; continue; }
        if ((c == '*' || c == '_') && n == c) { bold ^= 1; q += 2; continue; }
        if (c == '*' || (c == '_' && (q == 0 || lb[q - 1] == ' ' || n == ' ' || !n))) {
            ital ^= 1;
            q++;
            continue;
        }
        if (c == '[' || (c == '!' && n == '[')) {
            a = find_ch(q, ']');
            if (a + 1 < ln && lb[a + 1] == '(' && (b = find_ch(a, ')')) < ln) {
                if (c == '!') {
                    emit_str("[IMG: ", P_IMG);
                    for (q += 2; q < a; q++) emit(lb[q], P_IMG);
                    emit(']', P_IMG);
                } else {
                    for (q++; q < a; q++) emit(lb[q], P_LINK);
                }
                q = b + 1;
                continue;
            }
        }
        col = bold ? P_BOLD : ital ? P_ITAL : bc;
        if (c < 32 || c > 126) c = ' ';
        emit(c, col);
        q++;
    }
}

/* Inline text from window offset q to the end of the source line. */
static void inline_rest(uint32_t p, uint32_t e, uint16_t q, uint8_t bc)
{
    for (;;) {
        inline_md(q, bc);
        p += ln;
        if (p >= e) return;
        ln = (e - p > LB_MAX) ? LB_MAX : (uint16_t)(e - p);
        buf_read(p, lb, ln);
        q = 0;
    }
}

static uint8_t digit(uint8_t c) { return c >= '0' && c <= '9'; }

/* Render the source line at p (rows go to the screen unless counting). */
static void render_line(uint32_t p)
{
    uint32_t e = line_end(p);
    uint16_t q = 0, r;
    uint8_t lv = 0, ind = 0, c, x, col, k;
    rlen = 0;
    hang = 0;
    maxlen = 0;
    bold = ital = code = 0;
    ln = (e - p > LB_MAX) ? LB_MAX : (uint16_t)(e - p);
    if (ln) buf_read(p, lb, ln); /* buf_read must not get 0 bytes */
    if (fence || is_fence(p)) {
        if (is_fence(p)) {
            fence ^= 1;
            emit(' ', P_TEXT);
            for (x = 1; x < cols - 1; x++) emit(G_DASH, P_BLOCKBAR);
            flush();
            return;
        }
        emit(G_QBAR, P_BLOCKBAR);
        emit(' ', P_TEXT);
        hang = 2;
        for (q = 0; q < ln; q++) {
            c = lb[q];
            emit((c < 32 || c > 126) ? ' ' : c, P_BLOCK);
        }
        flush();
        return;
    }
    while (q < ln && lb[q] == ' ' && ind < 40) { ind++; q++; }
    c = (q < ln) ? lb[q] : 0;
    /* heading */
    while (q + lv < ln && lv < 7 && lb[q + lv] == '#') lv++;
    if (lv >= 1 && lv <= 6 && q + lv < ln && lb[q + lv] == ' ') {
        col = lv == 1 ? P_H1 : lv == 2 ? P_H2 : lv == 3 ? P_H3 : P_H4;
        inline_rest(p, e, q + lv + 1, col);
        flush();
        if (lv <= 2) {
            x = maxlen;
            rlen = 0;
            while (rlen < x) emit(lv == 1 ? G_HLINE : G_DASH, col);
            flush();
        }
        return;
    }
    /* rule: three or more - * or _ and nothing else */
    if (c == '-' || c == '*' || c == '_') {
        r = q;
        k = 0;
        while (r < ln && (lb[r] == c || lb[r] == ' ')) { if (lb[r] == c) k++; r++; }
        if (r == ln && k >= 3) {
            for (x = 0; x < cols; x++) emit(G_HLINE, P_RULE);
            flush();
            return;
        }
    }
    /* block quote (nested with >>) */
    if (c == '>') {
        while (q < ln && (lb[q] == '>' || lb[q] == ' ')) {
            if (lb[q] == '>') {
                emit(G_QBAR, P_QBAR);
                emit(' ', P_TEXT);
            }
            q++;
        }
        hang = rlen;
        inline_rest(p, e, q, P_QUOTE);
        flush();
        return;
    }
    /* lists: indent by 2 per nesting level */
    r = q;
    while (r < ln && digit(lb[r])) r++;
    if (((c == '*' || c == '-' || c == '+') && q + 1 < ln && lb[q + 1] == ' ') ||
        (r > q && r + 1 < ln && lb[r] == '.' && lb[r + 1] == ' ')) {
        for (x = 0; x < (ind & 0xFE) && x < 20; x++) emit(' ', P_TEXT);
        emit(' ', P_TEXT);
        if (r > q) {
            for (; q <= r; q++) emit(lb[q], P_MARK);
        } else {
            /* v1.04: task items "- [ ] " / "- [x] " ("[X]", "*" / "+" too):
             * a box glyph replaces the bullet and the brackets. Both glyphs
             * are in the font already: $88 is the reversed bullet (a box
             * with a round hole) and $F8 the reversed "x" (a box with an x
             * cut out); the font's top 128 glyphs are the reversed copies
             * video_init makes. */
            k = (q + 4 < ln && lb[q + 2] == '[' && lb[q + 4] == ']' &&
                 (q + 5 == ln || lb[q + 5] == ' ')) ? (uint8_t)(lb[q + 3] | 0x20) : 0;
            if (k == ' ') { emit(G_BOX, P_MARK); q += 4; }
            else if (k == 'x') { emit(G_BOXX, P_DONE); q += 4; }
            else emit(G_BULLET, P_MARK);
            q++;
        }
        emit(' ', P_TEXT);
        hang = rlen;
        inline_rest(p, e, (uint16_t)(q + 1), P_TEXT);
        flush();
        return;
    }
    inline_rest(p, e, 0, P_TEXT);
    flush();
}

/* ---- View state: first source line shown, rows of it skipped, and the
 * code-fence state at that line. -------------------------------------------- */
static uint32_t ptop;
static uint16_t pskip;
static uint8_t pfence;

static uint16_t rows_of(uint32_t p, uint8_t f)
{
    counting = 1;
    fence = f;
    rowi = 0;
    skip = 0;
    render_line(p);
    counting = 0;
    return rowi;
}

static void pv_draw(void)
{
    uint32_t p = ptop;
    L = text_len();
    fence = pfence;
    skip = pskip;
    y = 0;
    while (y < TEXT_ROWS && (p < L || p == 0)) {
        rowi = 0;
        render_line(p);
        skip = 0;
        p = line_end(p) + 1;
        if (p > L) break;
    }
    if (y < TEXT_ROWS) clear_rows((uint8_t)(y + TEXT_TOP), STATUS_ROW);
    status_line(cols == 80 ? " PREVIEW  UP/DOWN scroll  LEFT/RIGHT page  HOME top  CLR end  P prefs  ESC edit"
                           : " PREVIEW ESC=EDIT P=PREFS UP/DN L/R");
}

static uint8_t scroll_down(void)
{
    uint32_t n;
    if (pskip + 1 < rows_of(ptop, pfence)) {
        pskip++;
        return 1;
    }
    n = line_end(ptop) + 1;
    if (n >= L) return 0;
    rows_of(ptop, pfence); /* leaves the fence state after this line */
    pfence = fence;
    ptop = n;
    pskip = 0;
    return 1;
}

static uint8_t scroll_up(void)
{
    uint32_t pr;
    if (pskip) {
        pskip--;
        return 1;
    }
    if (!ptop) return 0;
    pr = line_start(ptop - 1);
    if (is_fence(pr)) pfence ^= 1;
    ptop = pr;
    pskip = (uint16_t)(rows_of(ptop, pfence) - 1);
    return 1;
}

__attribute__((noinline)) uint8_t preview_ov(uint8_t resume)
{
    uint32_t p;
    uint8_t k, i, caps = PEEK(0xD611) & 0x40;
    L = text_len();
    /* start at the first line on the editor screen (or where we were
     * before the Preferences window) */
    if (!resume) {
        ptop = line_start(top < L ? top : 0);
        pskip = 0;
        pfence = 0;
        for (p = 0; p < ptop; p = line_end(p) + 1)
            if (is_fence(p)) pfence ^= 1;
    }
    if (mouse_on) {
        mouse_on = 0;
        spr_pointer(0, 0, 0);
    }
    for (;;) {
        menu_bar_draw();
        pv_draw();
        do {
            k = get_key();
            if ((PEEK(0xD611) & 0x40) != caps) {
                caps ^= 0x40;
                k = caps ? 0xFF : 0xFE;
            }
        } while (!k);
        if (k == 0x1B || k == 0x03 || k == 0x15 || k == 0xD5) break;
        if (k == 0x11 && (PEEK(0xD611) & 0x04)) break; /* CTRL+Q */
        if (k == 'p' || k == 'P' || k == 0x10 || k == 0xD0) { /* Preferences window */
            flush_keys();
            return 1;
        }
        if (key_mod & 0x08) {   /* MEGA+cursor: top / last page, page up / down */
            if (k == 0xEE) k = (key_mod & 0x03) ? 0x13 : 0x93;
            else if (k == 0xED) k = (key_mod & 0x03) ? 0x9D : 0x1D;
        }
        switch (k) {
        case 0x11: scroll_down(); break;
        case 0x91: scroll_up(); break;
        case 0x1D: case ' ': for (i = 0; i < TEXT_ROWS - 1; i++) scroll_down(); break;
        case 0x9D: for (i = 0; i < TEXT_ROWS - 1; i++) scroll_up(); break;
        case 0x13: ptop = 0; pskip = 0; pfence = 0; break;
        case 0x93: /* CLR: last page, with the last row at the bottom */
            while (scroll_down()) {}
            for (i = 0; i < TEXT_ROWS - 1; i++) scroll_up();
            break;
        case 0xFF: set_mode(80); break;
        case 0xFE: set_mode(40); break;
        case 0x17: case 0xD7: case 0x97: case 0xF7: case 0xF8:
            set_mode(cols == 80 ? 40 : 80);
            break;
        }
    }
    flush_keys();
    return 0;
}

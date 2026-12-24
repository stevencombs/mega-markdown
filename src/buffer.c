/*
 * MEGA#Markdown v1.05 - gap buffer in chip RAM (banks 4-5).
 * Copyright (c) 2027 retroCombs Media, LLC. MIT License (see LICENSE).
 *
 * The text lives in one gap buffer at BUF_BASE. Logical position p is the
 * p-th character of the document; the cursor is always at the gap start.
 * Every change goes through gap_to / buf_insert_far / buf_delete, which
 * also keep cur_line (1 + newlines before the cursor) exact: each byte that
 * crosses the gap, is inserted or is deleted is checked for a newline, so
 * the line number can never drift or underflow.
 */
#include "mm.h"

uint32_t gs = 0;          /* gap start == cursor (logical position) */
uint32_t ge = BUF_SIZE;   /* gap end (physical) */
uint16_t cur_line = 1;
uint8_t dirty = 0;

static uint8_t cache[256];
/* Shared 512-byte scratch: the SD/floppy sector buffer and the word count
 * read buffer (never in use at the same time). Page aligned for Hyppo
 * setname, which reads the file name from the start of a page. */
uint8_t scratch[512] __attribute__((aligned(256)));
static uint32_t cache_base = END_POS;
static uint16_t nl_count;

uint32_t text_len(void) { return gs + (BUF_SIZE - ge); }

void cache_flush(void) { cache_base = END_POS; }

uint8_t char_at(uint32_t p)
{
    uint32_t ph = (p < gs) ? p : p + (ge - gs);
    uint32_t b = ph & ~0xFFUL;
    if (b != cache_base) {
        lcopy(BUF_BASE + b, (uint32_t)cache, 256);
        cache_base = b;
    }
    return cache[(uint8_t)ph];
}

/* DMA copy of any length (lcopy's count is 16 bits). Source and
 * destination may overlap only when dst < src. */
static void far_copy(uint32_t src, uint32_t dst, uint32_t n)
{
    uint16_t k;
    while (n) {
        k = n > 0x8000UL ? 0x8000U : (uint16_t)n;
        lcopy(src, dst, k);
        src += k;
        dst += k;
        n -= k;
    }
}

/* Newlines in n bytes of the physical buffer from ph. Counted per 256-byte
 * block in an 8-bit counter and summed in a global (llvm-mos 23.4
 * miscompiled a 16-bit local counter in this loop). */
static uint16_t count_nl_phys(uint32_t ph, uint32_t n)
{
    uint16_t k;
    uint8_t i, c8;
    nl_count = 0;
    cache_base = END_POS;
    while (n) {
        k = n > 256 ? 256 : (uint16_t)n;
        lcopy(BUF_BASE + ph, (uint32_t)cache, k);
        c8 = 0;
        i = 0;
        do {
            if (cache[i] == '\n') c8++;
            i++;
        } while (i != (uint8_t)k);
        nl_count += c8;
        ph += k;
        n -= k;
    }
    cache_base = END_POS;
    return nl_count;
}

/* Line ends in [from, gs): the text before the gap is stored in order
 * (v1.02 line numbers). */
uint16_t nl_before_gap(uint32_t from)
{
    return count_nl_phys(from, gs - from);
}

void gap_to(uint32_t p)
{
    uint32_t n, chunk, gl, L = text_len();
    if (p > L) p = L;
    cache_base = END_POS;
    while (p < gs) {
        n = gs - p;
        gl = ge - gs;
        chunk = n < gl ? n : gl;
        if (!chunk) break; /* a DMA count of 0 copies 64 KB */
        if (chunk > 0x8000UL) chunk = 0x8000UL;
        cur_line -= count_nl_phys(gs - chunk, chunk);
        lcopy(BUF_BASE + gs - chunk, BUF_BASE + ge - chunk, (size_t)chunk);
        gs -= chunk;
        ge -= chunk;
    }
    while (p > gs) {
        n = p - gs;
        gl = ge - gs;
        chunk = n < gl ? n : gl;
        if (!chunk) break; /* a DMA count of 0 copies 64 KB */
        if (chunk > 0x8000UL) chunk = 0x8000UL;
        cur_line += count_nl_phys(ge, chunk);
        lcopy(BUF_BASE + ge, BUF_BASE + gs, (size_t)chunk);
        gs += chunk;
        ge += chunk;
    }
    if (cur_line == 0) cur_line = 1;
}

/* Insert len bytes from far address src at logical pos. The cursor ends up
 * after the inserted text. Returns 0 (and changes nothing) if it does not
 * fit. */
uint8_t buf_insert_far(uint32_t pos, uint32_t src, uint32_t len)
{
    if (!len) return 1;
    gap_to(pos);
    if (ge - gs <= len) return 0;
    far_copy(src, BUF_BASE + gs, len);
    cur_line += count_nl_phys(gs, len);
    gs += len;
    cache_base = END_POS;
    dirty = 1;
    wc_invalidate();
    return 1;
}

/* Delete len bytes at logical pos (clamped to the text). Cursor ends at pos. */
void buf_delete(uint32_t pos, uint32_t len)
{
    uint32_t L = text_len();
    if (pos > L) pos = L;
    if (len > L - pos) len = L - pos;
    if (!len) return;
    gap_to(pos + len);
    cur_line -= count_nl_phys(pos, len);
    if (cur_line == 0) cur_line = 1;
    gs = pos;
    cache_base = END_POS;
    dirty = 1;
    wc_invalidate();
}

/* Copy n logical bytes from pos into dst (bank 0). Reads past the end give 0. */
void buf_read(uint32_t pos, uint8_t *dst, uint16_t n)
{
    uint32_t L = text_len();
    uint16_t a;
    if (!n) return; /* a DMA count of 0 would copy 64 KB */
    if (pos >= L) { memset(dst, 0, n); return; }
    if (pos + n > L) {
        memset(dst + (uint16_t)(L - pos), 0, (uint16_t)(pos + n - L));
        n = (uint16_t)(L - pos);
    }
    if (pos < gs) {
        a = (gs - pos < n) ? (uint16_t)(gs - pos) : n;
        lcopy(BUF_BASE + pos, (uint32_t)dst, a);
        dst += a;
        n -= a;
        pos += a;
    }
    if (n) lcopy(BUF_BASE + pos + (ge - gs), (uint32_t)dst, n);
}

void buf_reset(void)
{
    gs = 0;
    ge = BUF_SIZE;
    cur_line = 1;
    cache_base = END_POS;
    wc_invalidate();
}

/* v1.04 (M4): scan back in 256-byte blocks, each one DMA read (buf_read
 * handles the gap) and an 8-bit loop, instead of one char_at() per byte. */
uint32_t line_start(uint32_t p)
{
    uint16_t k;
    uint8_t i;
    while (p) {
        k = p > 256 ? 256 : (uint16_t)p;
        buf_read(p - k, cache, k);
        cache_base = END_POS;
        i = (uint8_t)k;          /* 256 wraps to 0: the loop starts at 255 */
        do {
            i--;
            if (cache[i] == '\n') return p - k + i + 1;
        } while (i);
        p -= k;
    }
    return 0;
}

uint32_t line_end(uint32_t p)
{
    uint32_t L = text_len();
    while (p < L && char_at(p) != '\n') p++;
    return p;
}

/* Start of line number `line` (1-based); the last line if there are fewer. */
uint32_t pos_of_line(uint16_t line)
{
    uint32_t p = 0, L = text_len(), last = 0;
    uint16_t n = 1;
    if (line <= 1) return 0;
    while (p < L) {
        if (char_at(p) == '\n') {
            n++;
            last = p + 1;
            if (n == line) return last;
        }
        p++;
    }
    return last;
}

/* ---- Word count, computed in the background ---------------------------
 * A word is a run of characters between spaces/tabs/newlines that holds
 * at least one letter or digit (so Markdown markers such as "*", "-", "#"
 * or "---" on their own are not counted). The main loop calls wc_step
 * while no key is waiting; each call scans up to 1 KB, so typing never
 * waits for a full recount. */
uint32_t wc_words = 0;
uint8_t wc_ready = 0;
static uint32_t wc_pos, wc_cnt;
static uint8_t wc_inword, wc_hasalnum;

void wc_invalidate(void)
{
    wc_pos = 0;
    wc_cnt = 0;
    wc_inword = 0;
    wc_hasalnum = 0;
    wc_ready = 0;
}

uint8_t wc_step(void)
{
    uint32_t L;
    uint16_t n;
    uint8_t i, c, blk;
    if (wc_ready) return 0;
    L = text_len();
    for (blk = 0; blk < 4; blk++) {
        if (wc_pos >= L) {
            if (wc_inword && wc_hasalnum) wc_cnt++;
            wc_inword = 0;
            wc_words = wc_cnt;
            wc_ready = 1;
            return 1;
        }
        n = (L - wc_pos > 256) ? 256 : (uint16_t)(L - wc_pos);
        buf_read(wc_pos, scratch, n);
        i = 0;
        do {
            c = scratch[i];
            if (c == ' ' || c == '\n' || c == '\t') {
                if (wc_inword && wc_hasalnum) wc_cnt++;
                wc_inword = 0;
                wc_hasalnum = 0;
            } else {
                wc_inword = 1;
                if ((c >= '0' && c <= '9') || ((c | 0x20) >= 'a' && (c | 0x20) <= 'z'))
                    wc_hasalnum = 1;
            }
            i++;
        } while (i != (uint8_t)n);
        wc_pos += n;
    }
    return 0;
}

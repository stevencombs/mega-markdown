/*
 * MEGA#Markdown - proof of concept v0.1
 * A native long-form Markdown editor for the MEGA65.
 *
 * Copyright (c) 2027 retroCombs Media, LLC. MIT License (see LICENSE).
 *
 * Built with llvm-mos and mega65-libc. See docs/POC-NOTES.md for what
 * works, the limits, and the items still marked VERIFY.
 */
#include <stdint.h>
#include <string.h>
#include <cbm.h>
#include <mega65/memory.h>
#include <mega65/fileio.h>

#undef POKE
#undef PEEK
#define POKE(a, v) (*(volatile uint8_t *)(a) = (uint8_t)(v))
#define PEEK(a) (*(volatile uint8_t *)(a))

/* ---- Memory layout ----------------------------------------------------
 * Screen RAM: $0800 in bank 0 (80x25 = 2000 bytes, same place the C65
 *   KERNAL uses).
 * Text buffer: chip RAM banks 4-5 ($40000-$5EFFF). The User's Guide
 *   (memory chapter) says a program that does not use the BASIC bitmap
 *   graphics system may use all of banks 4 and 5.
 * Font: our own 256-glyph ASCII font at $5F000 (2 KB).
 * Colour RAM: $FF80000.
 */
#define SCREEN ((uint8_t *)0x0800)
#define COLRAM 0xFF80000UL
#define FONT_ADDR 0x5F000UL
#define BUF_BASE 0x40000UL
#define BUF_SIZE 0x1F000UL /* 126,976 bytes */
#define END_POS 0xFFFFFFFFUL
#define TEXT_ROWS 24

#define FILE_NAME "NOTES.MD"
#define TAB_WIDTH 4

/* Colours (standard C64/MEGA65 palette indexes) */
#define COL_BG 6     /* blue */
#define COL_TEXT 1   /* white */
#define COL_STATUS 15 /* light grey (status bar is drawn inverted) */

extern const uint8_t font_data[2048];
uint16_t hyppo_writefile(void);
uint8_t hyppo_geterror(void);
uint8_t sd_open(const char *name);
uint16_t hyppo_readfile(void);
void kernal_setbnk00(void);
void irq_off(void);
void irq_on(void);
void kernal_enter(void);
void kernal_leave(void);
void system_reset(void);

/* ---- Editor state ----------------------------------------------------- */
static uint8_t cols = 80;
static uint32_t gs = 0;        /* gap start == cursor (logical position) */
static uint32_t ge = BUF_SIZE; /* gap end */
static uint32_t top = 0;       /* logical position of the first shown row */
static uint16_t cur_line = 1;
static uint8_t dirty = 0;
static uint8_t quit_armed = 0;
static char msg[48];
/* Page aligned: Hyppo setname reads the file name from the start of the
 * page given in Y (it ignores X), so the name is copied here first. */
static uint8_t sector[512] __attribute__((aligned(256)));

/* ---- Small string helpers -------------------------------------------- */
static char *put_str(char *d, const char *s)
{
    while (*s) *d++ = *s++;
    return d;
}

static char *put_u32(char *d, uint32_t v)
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

static void set_msg(const char *s)
{
    strncpy(msg, s, sizeof(msg) - 1);
    msg[sizeof(msg) - 1] = 0;
}

/* ---- Gap buffer in far chip RAM -------------------------------------- */
static uint8_t cache[256];
static uint32_t cache_base = END_POS;

static uint32_t text_len(void) { return gs + (BUF_SIZE - ge); }

static uint8_t char_at(uint32_t p)
{
    uint32_t ph = (p < gs) ? p : p + (ge - gs);
    uint32_t b = ph & ~0xFFUL;
    if (b != cache_base) {
        lcopy(BUF_BASE + b, (uint32_t)cache, 256);
        cache_base = b;
    }
    return cache[(uint8_t)ph];
}

/* Count the newlines in n bytes of the physical buffer starting at ph.
 * Uses the read cache as scratch space (and invalidates it). */
static uint16_t nl_count; /* result of count_nl_phys (a global: see below) */
static uint16_t count_nl_phys(uint32_t ph, uint32_t n)
{
    uint16_t k;
    uint8_t i, c8;
    /* Counted per 256-byte block in an 8-bit counter, then added to a
     * global. (llvm-mos 23.4 miscompiled a 16-bit local counter here: the
     * loop incremented a scratch register and returned 0.) */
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

/* Move the gap so that the cursor is at logical position p (clamped to the
 * text). The line counter is kept here, at the lowest level: every byte
 * that crosses the gap is checked for a newline, so cur_line always equals
 * 1 + the number of newlines before the cursor and can never underflow. */
static void gap_to(uint32_t p)
{
    uint32_t n, chunk, gl, L = text_len();
    if (p > L) p = L;
    cache_base = END_POS;
    while (p < gs) {
        n = gs - p;
        gl = ge - gs;
        chunk = n < gl ? n : gl;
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
        if (chunk > 0x8000UL) chunk = 0x8000UL;
        cur_line += count_nl_phys(ge, chunk);
        lcopy(BUF_BASE + ge, BUF_BASE + gs, (size_t)chunk);
        gs += chunk;
        ge += chunk;
    }
    if (cur_line == 0) cur_line = 1; /* belt and braces: never show L0/L65535 */
}

/* Move the cursor (the line counter is kept by gap_to). */
static void move_to(uint32_t p)
{
    gap_to(p);
}

static uint8_t insert_char(uint8_t c)
{
    if (ge - gs <= 1) {
        set_msg("BUFFER FULL");
        return 0;
    }
    lpoke(BUF_BASE + gs, c);
    gs++;
    cache_base = END_POS;
    if (c == '\n') cur_line++;
    dirty = 1;
    return 1;
}

static void backspace(void)
{
    if (gs == 0) return;
    if (char_at(gs - 1) == '\n' && cur_line > 1) cur_line--;
    gs--;
    cache_base = END_POS;
    dirty = 1;
}

static void delete_forward(void)
{
    if (ge >= BUF_SIZE) return;
    ge++;
    cache_base = END_POS;
    dirty = 1;
}

/* ---- Rows (soft wrap at the screen width) ---------------------------- */
static uint32_t line_start(uint32_t p)
{
    while (p > 0 && char_at(p - 1) != '\n') p--;
    return p;
}

/* Start of the display row after the one starting at p, or END_POS when
 * the row runs to the end of the text. Soft word wrap: a row breaks after
 * the last space that fits, so the next row starts with the next word (no
 * leading space). Only a word longer than the screen width is cut. */
static uint32_t next_row(uint32_t p)
{
    uint32_t L = text_len(), q;
    uint8_t i, c, last = 0xFF;
    for (i = 0; i < cols; i++) {
        q = p + i;
        if (q >= L) return END_POS;
        c = char_at(q);
        if (c == '\n') return q + 1;
        if (c == ' ') last = i;
    }
    q = p + cols;
    if (q >= L) return q; /* exactly full last row: the cursor goes below */
    c = char_at(q);
    if (c == '\n') return q; /* row is exactly full, newline follows */
    if (last == 0xFF) return q; /* one long word: hard break */
    return p + last + 1;
}

/* Start of the display row that holds position p. */
static uint32_t row_start(uint32_t p)
{
    uint32_t r = line_start(p), n;
    for (;;) {
        n = next_row(r);
        if (n == END_POS || n > p) return r;
        r = n;
    }
}

/* Highest cursor column in the row starting at r. */
static uint32_t row_limit(uint32_t r)
{
    uint32_t n = next_row(r);
    if (n == END_POS) return text_len() - r;
    return n - r - 1;
}

static void cursor_up(void)
{
    uint32_t rs = row_start(gs), col = gs - rs, prs, lim;
    if (rs == 0) return;
    prs = row_start(rs - 1);
    lim = row_limit(prs);
    if (col > lim) col = lim;
    move_to(prs + col);
}

static void cursor_down(void)
{
    uint32_t rs = row_start(gs), col = gs - rs, nr, lim;
    nr = next_row(rs);
    if (nr == END_POS) return;
    lim = row_limit(nr);
    if (col > lim) col = lim;
    move_to(nr + col);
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

/* ---- Video (VIC-IV) --------------------------------------------------- */
static void wait_frame(void)
{
    while (PEEK(0xD012) != 0x20) {}
    while (PEEK(0xD012) == 0x20) {}
}

static void set_mode(uint8_t c)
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
     * offset). 40 columns: conio uses $4E, which starts the text 2 pixels
     * left of the side border edge, so the first column lost its left
     * pixels. Start it exactly at the side border edge instead: the
     * single side border width (SDBDRWD, $D05C + bits 0-5 of $D05D) that
     * the VIC-IV just set for this mode (Xemu vic4.c computes the 40-column
     * character start the same way). */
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

static void video_init(void)
{
    POKE(0x00, 65); /* 40 MHz */
    lcopy((uint32_t)font_data, FONT_ADDR, 2048);
    set_mode(80);
}

static void draw_text_at(uint8_t x, uint8_t y, const char *s, uint8_t inv)
{
    uint8_t *d = SCREEN + (uint16_t)y * cols + x;
    while (*s && x < cols) {
        *d++ = (uint8_t)(*s++) | inv;
        x++;
    }
}

static void clear_rows(uint8_t from, uint8_t to, uint8_t ch)
{
    memset(SCREEN + (uint16_t)from * cols, ch, (uint16_t)(to - from) * cols);
}

static void draw_status(void)
{
    char line[96];
    char *p = line;
    uint32_t col = gs - line_start(gs) + 1;
    uint8_t i;
    if (msg[0]) {
        /* A message wins over the line/column/size numbers, so it is never
         * cut off (messages are kept to 38 characters or less). */
        p = put_str(p, " ");
        if (cols == 80) {
            p = put_str(p, "MEGA#Markdown  ");
            p = put_str(p, FILE_NAME);
            p = put_str(p, dirty ? "*  " : "   ");
        }
        p = put_str(p, msg);
    } else if (cols == 80) {
        p = put_str(p, " MEGA#Markdown POC  ");
        p = put_str(p, FILE_NAME);
        p = put_str(p, dirty ? "* " : "  ");
        p = put_str(p, " Ln ");
        p = put_u32(p, cur_line);
        p = put_str(p, "  Col ");
        p = put_u32(p, col);
        p = put_str(p, "  ");
        p = put_u32(p, text_len());
        p = put_str(p, " chars  80 col  ");
    } else {
        p = put_str(p, " ");
        p = put_str(p, FILE_NAME);
        p = put_str(p, dirty ? "* " : "  ");
        p = put_str(p, "L");
        p = put_u32(p, cur_line);
        p = put_str(p, " C");
        p = put_u32(p, col);
        p = put_str(p, " 40c ");
    }
    if (p > line + cols) p = line + cols;
    while (p < line + cols) *p++ = ' ';
    *p = 0;
    for (i = 0; i < cols; i++)
        SCREEN[(uint16_t)TEXT_ROWS * cols + i] = (uint8_t)line[i] | 0x80;
}

static void redraw(void)
{
    uint32_t r, L = text_len(), p, n, lim;
    uint8_t y, i, c;
    uint8_t *d;
    keep_cursor_visible();
    r = top;
    for (y = 0; y < TEXT_ROWS; y++) {
        d = SCREEN + (uint16_t)y * cols;
        i = 0;
        if (r != END_POS) {
            n = next_row(r);
            lim = (n == END_POS) ? L : n;
            for (p = r; p < lim && i < cols; p++) {
                c = char_at(p);
                if (c == '\n') break;
                if (c < 32 || c > 126) c = ' ';
                if (p == gs) c |= 0x80;
                d[i++] = c;
            }
            /* cursor on the newline, or at the very end of the text */
            if (i < cols && p == gs && (p < lim || n == END_POS)) d[i++] = ' ' | 0x80;
            r = n;
        }
        while (i < cols) d[i++] = ' ';
    }
    draw_status();
}

/* ---- Keyboard (hardware typing queue) -------------------------------- */
static uint8_t get_key(void)
{
    uint8_t k = PEEK(0xD610);
    if (k) POKE(0xD610, 0);
    return k;
}

static void flush_keys(void)
{
    while (PEEK(0xD610)) POKE(0xD610, 0);
}

static uint8_t wait_key(void)
{
    uint8_t k;
    while (!(k = get_key())) {}
    return k;
}

/* ---- Floppy / D81 (KERNAL, device 8) ---------------------------------- */
/* Read the drive status line from channel 15, which must already be open.
 * (Closing channel 15 makes CBM DOS close every other file on the drive,
 * so a load must keep it open while the data file is open.) */
static void read_status_ch15(void)
{
    char *p = msg;
    uint8_t c, n = 0;
    p = put_str(p, "DISK: ");
    cbm_k_chkin(15);
    while (n < 30) {
        c = cbm_k_chrin();
        if (c == 13 || (cbm_k_readst() & 0xC3)) break;
        *p++ = (char)c;
        n++;
    }
    *p = 0;
    cbm_k_clrch();
}

static uint8_t open_ch15(void)
{
    kernal_setbnk00();
    cbm_k_setlfs(15, 8, 15);
    cbm_k_setnam("");
    if (cbm_k_open() || (cbm_k_readst() & 0x80)) {
        cbm_k_close(15);
        set_msg("DISK: NO DRIVE 8 (MOUNT A D81)");
        return 0;
    }
    return 1;
}

static void read_dos_status(void)
{
    if (!open_ch15()) return;
    read_status_ch15();
    cbm_k_close(15);
}

static uint8_t status_ok(void) { return msg[6] == '0' && msg[7] == '0'; }

static void disk_cmd(const char *cmd)
{
    kernal_setbnk00();
    cbm_k_setlfs(15, 8, 15);
    cbm_k_setnam(cmd);
    cbm_k_open();
    cbm_k_close(15);
}

static void after_kernal(void)
{
    kernal_leave();
    set_mode(cols);
    flush_keys();
}

static void floppy_save(void)
{
    uint32_t i, L = text_len();
    kernal_enter();
    if (!open_ch15()) { after_kernal(); return; }
    cbm_k_close(15);
    disk_cmd("S0:" FILE_NAME); /* scratch the old copy (error if none: fine) */
    kernal_setbnk00();
    cbm_k_setlfs(2, 8, 2);
    cbm_k_setnam(FILE_NAME ",S,W");
    if (cbm_k_open() == 0 && cbm_k_chkout(2) == 0) {
        for (i = 0; i < L; i++) {
            cbm_k_chrout(char_at(i));
            if (cbm_k_readst() & 0x83) break; /* device gone / timeout */
        }
    }
    cbm_k_clrch();
    cbm_k_close(2);
    read_dos_status();
    if (status_ok()) {
        dirty = 0;
        set_msg("SAVED TO FLOPPY (UNIT 8)");
    }
    after_kernal();
}

static void reset_buffer(void)
{
    gs = 0;
    ge = BUF_SIZE;
    top = 0;
    cur_line = 1;
    cache_base = END_POS;
}

/* Append a block of loaded bytes at the cursor (CR is dropped). */
static uint8_t load_block(uint8_t *b, uint16_t n)
{
    uint16_t i, m = 0;
    for (i = 0; i < n; i++)
        if (b[i] != '\r') b[m++] = b[i];
    if (ge - gs <= (uint32_t)m) return 0;
    if (m) lcopy((uint32_t)b, BUF_BASE + gs, m);
    gs += m;
    return 1;
}

static void finish_load(void)
{
    /* Trim trailing padding spaces (see the SD save notes). */
    while (gs > 0) {
        cache_base = END_POS;
        if (lpeek(BUF_BASE + gs - 1) != ' ') break;
        gs--;
    }
    cache_base = END_POS;
    gap_to(0);
    cur_line = 1;
    top = 0;
    dirty = 0;
}

static void floppy_load(void)
{
    uint8_t c, st;
    uint16_t n = 0;
    uint8_t ok = 1;
    kernal_enter();
    if (!open_ch15()) { after_kernal(); return; }
    kernal_setbnk00();
    cbm_k_setlfs(2, 8, 2);
    cbm_k_setnam(FILE_NAME ",S,R");
    if (cbm_k_open()) {
        cbm_k_close(2);
        cbm_k_close(15);
        set_msg("DISK: OPEN FAILED");
        after_kernal();
        return;
    }
    read_status_ch15(); /* e.g. "62,FILE NOT FOUND": keep the text as is */
    if (!status_ok()) {
        cbm_k_close(2);
        cbm_k_close(15);
        after_kernal();
        return;
    }
    reset_buffer();
    cbm_k_chkin(2);
    for (;;) {
        c = cbm_k_chrin();
        st = cbm_k_readst();
        if (st & 0xBF) break; /* error other than EOF */
        sector[n++] = c;
        if (n == sizeof(sector)) {
            if (!load_block(sector, n)) { ok = 0; break; }
            n = 0;
        }
        if (st & 0x40) break; /* EOF */
    }
    if (ok && n) ok = load_block(sector, n);
    cbm_k_clrch();
    cbm_k_close(2);
    cbm_k_close(15);
    finish_load();
    set_msg(ok ? "LOADED FROM FLOPPY" : "FILE TOO BIG, TRUNCATED");
    after_kernal();
}

/* ---- SD card (Hyppo) ---------------------------------------------------
 * Hyppo cannot create a file yet (mkfile is not finished in the shipped
 * Hyppo), and writefile (trap $1C) only overwrites sectors inside the
 * file's existing length: it fails as soon as the bytes left in the file
 * reach 0, and it never makes the file longer. A 0-byte NOTES.MD therefore
 * fails on the very first write (and Hyppo sets no error code for that).
 * So: NOTES.MD must already exist on the SD card and be at least as big as
 * the text (make it 64 KB on the Mac). The save measures the file first,
 * fills it from the start and pads the rest with spaces; loading trims that
 * padding again.
 */
static char *put_hex(char *d, uint8_t v)
{
    static const char hx[] = "0123456789ABCDEF";
    *d++ = '$';
    *d++ = hx[v >> 4];
    *d++ = hx[v & 15];
    return d;
}

static void sd_error(const char *what, uint8_t code)
{
    char *p = put_str(msg, what);
    p = put_str(p, " ERR ");
    *put_hex(p, code) = 0;
}

/* Open NOTES.MD; on failure put the reason in msg and return $FF. */
static uint8_t sd_open_notes(void)
{
    uint8_t fd;
    closeall();
    strcpy((char *)sector, FILE_NAME);
    fd = sd_open((const char *)sector);
    if (fd < 0xFD) return fd;
    sd_error(fd == 0xFD ? "SD: SETNAME" : fd == 0xFE ? "SD: NO NOTES.MD" : "SD: OPEN NOTES.MD",
             hyppo_geterror());
    return 0xFF;
}

static void sd_save(void)
{
    uint8_t fd;
    uint32_t L = text_len(), pos = 0, written = 0, size = 0;
    uint16_t i, n;
    char *p;

    /* Pass 1: measure the file (writefile cannot grow it). */
    fd = sd_open_notes();
    if (fd == 0xFF) return;
    while ((n = hyppo_readfile()) != 0) size += n;
    close(fd);
    if (size == 0) {
        set_msg("SD: NOTES.MD IS 0 BYTES, MAKE IT 64KB");
        return;
    }
    if (size < L) {
        p = put_str(msg, "SD: NOTES.MD ");
        p = put_u32(p, size);
        p = put_str(p, " B, TEXT ");
        p = put_u32(p, L);
        put_str(p, " B")[0] = 0;
        return;
    }

    /* Pass 2: overwrite it from the start, padding with spaces. */
    fd = sd_open_notes();
    if (fd == 0xFF) return;
    while (written < size) {
        for (i = 0; i < 512; i++) sector[i] = (pos < L) ? char_at(pos++) : ' ';
        POKE(0xD689, PEEK(0xD689) | 0x80); /* SD buffer, not the floppy buffer */
        lcopy((uint32_t)sector, 0xFFD6E00UL, 512);
        n = hyppo_writefile();
        if (n == 0) break;
        written += n;
    }
    close(fd);
    if (written < size) {
        sd_error("SD WRITE", hyppo_geterror());
        p = msg + strlen(msg);
        p = put_str(p, " AT ");
        put_u32(p, written)[0] = 0;
        return;
    }
    dirty = 0;
    p = put_str(msg, "SAVED TO SD NOTES.MD, ");
    p = put_u32(p, L);
    put_str(p, " B")[0] = 0;
}

static void sd_load(void)
{
    uint8_t fd, ok = 1;
    uint16_t n;
    uint32_t total = 0;
    fd = sd_open_notes();
    if (fd == 0xFF) return;
    reset_buffer();
    for (;;) {
        n = hyppo_readfile();
        if (n == 0) break;
        if (n > 512) n = 512;
        POKE(0xD689, PEEK(0xD689) | 0x80); /* SD buffer, not the floppy buffer */
        lcopy(0xFFD6E00UL, (uint32_t)sector, 512);
        total += n;
        if (!load_block(sector, (uint16_t)n)) { ok = 0; break; }
    }
    close(fd);
    finish_load();
    if (ok) {
        char *p = put_str(msg, "LOADED FROM SD, ");
        p = put_u32(p, total);
        put_str(p, " BYTES READ")[0] = 0;
    } else {
        set_msg("FILE TOO BIG, TRUNCATED");
    }
}

/* ---- RETURN with Markdown list continuation --------------------------
 * If the current line starts (after any indent) with "* ", "- ", "+ " or
 * "N. " (any number of digits), RETURN starts the next line with the same
 * indent and marker ("N+1. " for numbered lists). RETURN on a line that
 * holds only the marker removes it and leaves a blank line, which ends the
 * list (so two RETURNs in a row exit the list).
 */
static void insert_str(const char *t)
{
    while (*t) insert_char((uint8_t)*t++);
}

static void do_return(void)
{
    uint32_t ls = line_start(gs), L = text_len(), p = ls, q, num = 0;
    uint8_t ind = 0, nd = 0, c, mark = 0, k;
    char tmp[12];
    while (p < L && char_at(p) == ' ' && ind < 60) { ind++; p++; }
    c = (p < L) ? char_at(p) : 0;
    if ((c == '*' || c == '-' || c == '+') && p + 1 < L && char_at(p + 1) == ' ') {
        mark = c;
        p += 2;
    } else {
        while (p < L && nd < 9 && (c = char_at(p)) >= '0' && c <= '9') {
            num = num * 10 + (uint8_t)(c - '0');
            nd++;
            p++;
        }
        if (nd && p + 1 < L && char_at(p) == '.' && char_at(p + 1) == ' ') {
            mark = '.';
            p += 2;
        }
    }
    if (!mark || gs < p) { /* not a list line, or cursor inside the marker */
        insert_char('\n');
        return;
    }
    q = p;
    while (q < L && char_at(q) != '\n') q++;
    if (q == p && gs == p) { /* only the marker: remove it, end the list */
        while (gs > ls) backspace();
        return;
    }
    insert_char('\n');
    for (k = 0; k < ind; k++) insert_char(' ');
    if (mark == '.') {
        *put_u32(tmp, num + 1) = 0;
        insert_str(tmp);
        insert_str(". ");
    } else {
        insert_char(mark);
        insert_char(' ');
    }
}

/* ESC, RUN/STOP or CTRL+Q: quit at once if saved, else ask once more. */
static void try_quit(void)
{
    if (quit_armed || !dirty) system_reset();
    quit_armed = 1;
    set_msg("UNSAVED! ESC OR CTRL+Q AGAIN TO QUIT");
}

/* ---- Help / about screen --------------------------------------------- */
static const char *const help_lines[] = {
    "MEGA#Markdown  proof of concept v0.1",
    "(c) 2027 retroCombs Media, LLC",
    "MIT License. Built with AI help.",
    "Tip: paypal.me/stevencombs",
    "",
    "CAPS LOCK down 80 col, up 40 col",
    "F7 or CTRL+W or MEGA+4  switch 80/40",
    "F1 or CTRL+A  this help",
    "F3 or CTRL+D  save floppy (unit 8)",
    "F4 or CTRL+L  load floppy (unit 8)",
    "F5 or CTRL+B  save SD",
    "F6 or CTRL+R  load SD",
    "Cursor keys move   HOME line start",
    "CLR (SHIFT+HOME)  top of document",
    "DEL backspace   INST delete right",
    "RETURN new line   TAB 4 spaces",
    "* or 1. list: RETURN adds the next",
    "  marker, RETURN on an empty one ends",
    "ESC or CTRL+Q quit (twice if unsaved)",
    "File: NOTES.MD (SD: make it 64KB)",
    "",
    "Press any key to go back.",
    0};

static void show_help(void)
{
    uint8_t y;
    clear_rows(0, TEXT_ROWS, ' ');
    for (y = 0; help_lines[y]; y++) draw_text_at(1, (uint8_t)(y + 1), help_lines[y], 0);
    draw_status();
    wait_key();
}

static void set_columns(uint8_t c)
{
    set_mode(c);
    set_msg(cols == 80 ? "80 COLUMNS" : "40 COLUMNS");
    redraw();
}

/* ---- Main loop -------------------------------------------------------- */
int main(void)
{
    uint8_t k, mod, caps_last, caps_now, i, need_redraw = 0;

    irq_off();
    video_init();
    flush_keys();
    reset_buffer();
    set_msg("F1 OR CTRL+A = HELP");
    caps_last = PEEK(0xD611) & 0x40;
    if (!caps_last) set_mode(40); /* start in the mode the key is set to */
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
            /* Redraw only when the typing queue is empty, so fast typing
             * is not lost (the hardware queue holds only a few keys). */
            if (need_redraw) {
                redraw();
                need_redraw = 0;
            }
            continue;
        }
        need_redraw = 1;
        mod = PEEK(0xD611);
        /* CTRL+Q gives $11, the same code as cursor down; the CTRL bit in
         * $D611 tells them apart. RUN/STOP ($03) also quits, in case the
         * host ESC key reaches the MEGA65 as RUN/STOP. */
        if (k == 0x11 && (mod & 0x04)) k = 0x1B;
        if (k == 0x03) k = 0x1B;
        if (k != 0x1B) quit_armed = 0;
        msg[0] = 0;

        /* CAPS LOCK upper-cases letters in the typing queue; undo that so
         * the key can act only as 40/80. SHIFT still gives capitals. */
        if ((mod & 0x40) && !(mod & 0x03) && k >= 'A' && k <= 'Z') k = (uint8_t)(k + 32);

        switch (k) {
        case 0x1D: if (gs < text_len()) move_to(gs + 1); break;   /* right */
        case 0x9D: if (gs > 0) move_to(gs - 1); break;            /* left */
        case 0x11: cursor_down(); break;                          /* down */
        case 0x91: cursor_up(); break;                            /* up */
        case 0x13: move_to(line_start(gs)); break;                /* HOME */
        case 0x93: gap_to(0); cur_line = 1; break;                /* CLR */
        case 0x14: backspace(); break;                            /* DEL */
        case 0x94: delete_forward(); break;                       /* INST */
        case 0x0D: do_return(); break;                            /* RETURN */
        case 0x09: for (i = 0; i < TAB_WIDTH; i++) insert_char(' '); break;
        /* Commands. Each has a function key and a CTRL (or MEGA) key, so
         * they still work when the host (for example macOS media keys)
         * swallows function keys before Xemu sees them. The CTRL codes come
         * from the $D610 CTRL table (matrix_to_ascii.vhdl) and do not clash
         * with any editing key. F2 and F8 (SHIFT+F1/F7) count as F1/F7. */
        case 0xF1: case 0xF2: case 0x01: show_help(); break;           /* F1, F2, CTRL+A */
        case 0xF7: case 0xF8: case 0x17: case 0x97:                    /* F7, F8, CTRL+W, MEGA+4 */
            set_columns(cols == 80 ? 40 : 80); break;
        case 0xF3: case 0x04: floppy_save(); break;                    /* F3, CTRL+D */
        case 0xF4: case 0x0C: floppy_load(); break;                    /* F4, CTRL+L */
        case 0xF5: case 0x02: sd_save(); break;                        /* F5, CTRL+B */
        case 0xF6: case 0x12: sd_load(); break;                        /* F6, CTRL+R */
        case 0x1B: try_quit(); break;                                  /* ESC, CTRL+Q, RUN/STOP */
        default:
            if (k >= 32 && k <= 126) insert_char(k);
            break;
        }
    }
    return 0;
}

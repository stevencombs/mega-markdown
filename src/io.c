/*
 * MEGA#Markdown v1.05 - floppy (KERNAL, unit 8) and SD card (Hyppo) I/O.
 * Copyright (c) 2027 retroCombs Media, LLC. MIT License (see LICENSE).
 */
#include <cbm.h>
#include <mega65/fileio.h>
#include "mm.h"

/* The sector buffer is the shared scratch buffer (buffer.c). */
#define sector scratch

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
        set_msg("DISK: NO DRIVE 8");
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
    /* KERNAL floppy I/O, including a mounted .d81, can change CHARPTR,
     * SCRNPTR and colour RAM. set_mode writes those registers through the
     * 28-bit I/O window, then the editor screen is redrawn so the text
     * and status bar come back instead of a blank white page. */
    set_mode(cols);
    editor_vic_fix();
    lpoke(0x0FFD3030UL, rom_d030);
    editor_refresh();
    flush_keys();
}

/* "S0:name" / "name,S,W" built from cur_name (in the low region: the
 * KERNAL reads it while its ROM is mapped). */
static char fname[28];
static const char *fn(const char *pre, const char *post)
{
    put_str(put_str(put_str(fname, pre), cur_name), post)[0] = 0;
    return fname;
}

void floppy_save(void)
{
    uint32_t i, L = text_len();
    uint8_t c;
    /* Prefer the F011 while a D81 is mounted. A KERNAL save on BASIC 65
     * V920413 can unmap ROM and leave the editor on a blank page. */
    ovl_load(OV_D);
    if (d81_present()) {
        d81_save();
        editor_refresh();
        return;
    }
    kernal_enter();
    if (!open_ch15()) {
        after_kernal();
        ovl_load(OV_D);
        d81_save();
        return;
    }
    cbm_k_close(15);
    disk_cmd(fn("S0:", "")); /* scratch the old copy (error if none: fine) */
    kernal_setbnk00();
    cbm_k_setlfs(2, 8, 2);
    cbm_k_setnam(fn("", ",S,W"));
    {
        uint8_t oerr = cbm_k_open();
        if (oerr == 5) {
            cbm_k_close(2);
            after_kernal();
            ovl_load(OV_D);
            d81_save();
            return;
        }
        if (oerr == 0 && cbm_k_chkout(2) == 0) {
            for (i = 0; i < L; i++) {
                c = char_at(i);
                if (c == '\n' && prefs.crlf) cbm_k_chrout('\r');
                cbm_k_chrout(c);
                if (cbm_k_readst() & 0x83) break; /* device gone / timeout */
            }
        }
    }
    cbm_k_clrch();
    cbm_k_close(2);
    read_dos_status();
    if (status_ok()) {
        dirty = 0;
        cur_dev = 8;
        set_msg("SAVED TO FLOPPY");
    } else if (!msg[0]) {
        set_msg("DISK: SAVE FAIL");
    }
    after_kernal();
    if (!dirty) { recover_mark_clean(); sound(2); }
}

/* Floppy directory ("$"): file names into FLIST (32 bytes each). Returns
 * the count, or $FF with msg set when there is no drive. */
uint8_t floppy_dir(void)
{
    uint8_t n = 0, c, q, i, line = 0;
    kernal_enter();
    if (!open_ch15()) { after_kernal(); return 0xFF; }
    kernal_setbnk00();
    cbm_k_setlfs(2, 8, 0);
    cbm_k_setnam("$");
    if (cbm_k_open() == 0 && cbm_k_chkin(2) == 0) {
        cbm_k_chrin(); cbm_k_chrin();            /* load address */
    while (n < 128 && line < 128) {
        uint8_t guard = 0, st;
        if (cbm_k_readst() & 0xC3) break;
        cbm_k_chrin();                        /* line link */
        c = cbm_k_chrin();
        st = cbm_k_readst();
        if (st & 0xC3) break;                 /* EOF, timeout, or device gone */
        cbm_k_chrin(); cbm_k_chrin();         /* block count */
        q = 0; i = 0;
        /* CBDOS can report EOF without a trailing 0. Stop on EOF, any
         * error, a 0 byte, or a runaway line so a mounted .d81 cannot
         * leave the editor stuck on READING DIRECTORY. */
        while (guard < 80) {
            c = cbm_k_chrin();
            st = cbm_k_readst();
            guard++;
            if (c == 0 || (st & 0x40)) break;
            if (st & 0x83) break;
            if (c == '"') q++;
            else if (q == 1 && i < 16) fname[i++] = (char)c;
        }
        fname[i] = 0;
        if (line++ && q == 2 && i) {          /* line 0 is the disk name */
            lcopy((uint32_t)fname, FLIST + (uint16_t)n * 32, 17);
            n++;
        }
        if (cbm_k_readst() & 0x43) break;
    }
    } else {
        cbm_k_clrch();
        cbm_k_close(2);
        cbm_k_close(15);
        set_msg("DISK: DIR FAILED");
        after_kernal();
        return 0xFF;
    }
    cbm_k_clrch();
    cbm_k_close(2);
    cbm_k_close(15);
    after_kernal();
    return n;
}

/* Preferences as a small SEQ file MM.CFG on the floppy. */
void prefs_save(void)
{
    uint8_t i;
    kernal_enter();
    if (!open_ch15()) { after_kernal(); return; }
    cbm_k_close(15);
    disk_cmd("S0:MM.CFG");
    kernal_setbnk00();
    cbm_k_setlfs(2, 8, 2);
    cbm_k_setnam("MM.CFG,S,W");
    if (cbm_k_open() == 0 && cbm_k_chkout(2) == 0)
        for (i = 0; i < sizeof(prefs); i++) cbm_k_chrout(((uint8_t *)&prefs)[i]);
    cbm_k_clrch();
    cbm_k_close(2);
    read_dos_status();
    after_kernal();
}

void prefs_load(void)
{
    uint8_t i;
    prefs_t p;
    kernal_enter();
    if (!open_ch15()) { after_kernal(); msg[0] = 0; return; }
    kernal_setbnk00();
    cbm_k_setlfs(2, 8, 2);
    cbm_k_setnam("MM.CFG,S,R");
    if (cbm_k_open() == 0) {
        read_status_ch15();
        if (status_ok() && cbm_k_chkin(2) == 0) {
            for (i = 0; i < sizeof(p); i++) {
                ((uint8_t *)&p)[i] = cbm_k_chrin();
                if (i == sizeof(p) - 2 && (cbm_k_readst() & 0x40)) { p.lnum = 0; break; } /* v1.0/1.01 file */
            }
            if (p.magic == PREFS_MAGIC && !(cbm_k_readst() & 0x80)) prefs = p;
        }
    }
    cbm_k_clrch();
    cbm_k_close(2);
    cbm_k_close(15);
    after_kernal();
    msg[0] = 0;
}

static void reset_buffer(void)
{
    buf_reset();
}

/* Append a block of loaded bytes at the cursor (CR is dropped). */
uint8_t io_load_block(uint8_t *b, uint16_t n)
{
    uint16_t i, m = 0;
    for (i = 0; i < n; i++)
        if (b[i] != '\r') b[m++] = b[i];
    if (ge - gs <= (uint32_t)m) return 0;
    if (m) lcopy((uint32_t)b, BUF_BASE + gs, m);
    gs += m; /* cur_line is set again in finish_load */
    return 1;
}

void io_finish_load(void)
{
    /* Trim trailing padding spaces (see the SD save notes). */
    while (gs > 0) {
        if (lpeek(BUF_BASE + gs - 1) != ' ') break;
        gs--;
    }
    cache_flush();
    gap_to(0);
    cur_line = 1;
    dirty = 0;
    after_load();
}

void floppy_load(void)
{
    uint8_t c, st;
    uint16_t n = 0;
    uint8_t ok = 1;
    ovl_load(OV_D);
    if (d81_present()) {
        d81_load();
        editor_refresh();
        return;
    }
    kernal_enter();
    if (!open_ch15()) {
        after_kernal();
        ovl_load(OV_D);
        d81_load();
        return;
    }
    kernal_setbnk00();
    cbm_k_setlfs(2, 8, 2);
    cbm_k_setnam(fn("", ",S,R"));
    {
        uint8_t oerr = cbm_k_open();
        if (oerr) {
            cbm_k_close(2);
            cbm_k_close(15);
            after_kernal();
            if (oerr == 5) {
                ovl_load(OV_D);
                d81_load();
                return;
            }
            set_msg("DISK: OPEN FAIL");
            return;
        }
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
            if (!io_load_block(sector, n)) { ok = 0; break; }
            n = 0;
        }
        if (st & 0x40) break; /* EOF */
    }
    if (ok && n) ok = io_load_block(sector, n);
    cbm_k_clrch();
    cbm_k_close(2);
    cbm_k_close(15);
    after_kernal(); /* ROM out again before after_load (code at $A000+) */
    io_finish_load();
    cur_dev = 8;
    set_msg(ok ? "LOADED FROM FLOPPY" : "FILE TOO BIG");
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
    /* Hyppo setname needs the name at the start of a page in the bottom
     * 32 KB of bank 0: our reserved page $1E00 (mm.h HYPPO_PAGE). */
    strcpy((char *)HYPPO_PAGE, cur_name);
    fd = sd_open((const char *)HYPPO_PAGE);
    if (fd < 0xFD) return fd;
    /* Hyppo mkfile is not implemented on this ROM, and calling trap $1E
     * crashes. SD Save As can only overwrite a file that already exists. */
    if (fd == 0xFE) {
        set_msg("SD: OVERWRITE EXISTING FILE ONLY");
        return 0xFF;
    }
    sd_error(fd == 0xFD ? "SD: SETNAME" : "SD: OPEN FAILED", hyppo_geterror());
    return 0xFF;
}

void sd_save(void)
{
    uint8_t fd;
    uint32_t L = text_len(), pos = 0, written = 0, size = 0;
    uint16_t i, n;
    uint8_t c, pend = 0;
    char *p;

    if (prefs.crlf) /* each LF becomes CR LF */
        for (i = 0, pos = 0; pos < L; pos++) if (char_at(pos) == '\n') written++;
    L += written;
    written = 0;
    pos = 0;
    /* Pass 1: measure the file (writefile cannot grow it). */
    fd = sd_open_notes();
    if (fd == 0xFF) return;
    while ((n = hyppo_readfile()) != 0) size += n;
    close(fd);
    if (size == 0) {
        set_msg("SD: FILE 0 BYTES");
        return;
    }
    if (size < L) {
        p = put_str(msg, "SD: FILE ");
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
        for (i = 0; i < 512; i++) {
            if (pend) { sector[i] = '\n'; pend = 0; continue; }
            c = (pos < text_len()) ? char_at(pos++) : ' ';
            if (c == '\n' && prefs.crlf) { c = '\r'; pend = 1; }
            sector[i] = c;
        }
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
    cur_dev = 1;
    recover_mark_clean();
    sound(2);
    p = put_str(msg, "SAVED TO SD, ");
    p = put_u32(p, L);
    put_str(p, " B")[0] = 0;
}

void sd_load(void)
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
        if (!io_load_block(sector, (uint16_t)n)) { ok = 0; break; }
    }
    close(fd);
    io_finish_load();
    cur_dev = 1;
    if (ok) {
        char *p = put_str(msg, "LOADED FROM SD, ");
        p = put_u32(p, total);
        put_str(p, " BYTES READ")[0] = 0;
    } else {
        set_msg("FILE TOO BIG");
    }
}


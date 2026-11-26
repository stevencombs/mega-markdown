/*
 * MEGA#Markdown v1.0 - floppy (KERNAL, unit 8) and SD card (Hyppo) I/O.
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

void floppy_save(void)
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
    buf_reset();
}

/* Append a block of loaded bytes at the cursor (CR is dropped). */
static uint8_t load_block(uint8_t *b, uint16_t n)
{
    uint16_t i, m = 0;
    for (i = 0; i < n; i++)
        if (b[i] != '\r') b[m++] = b[i];
    if (ge - gs <= (uint32_t)m) return 0;
    if (m) lcopy((uint32_t)b, BUF_BASE + gs, m);
    gs += m; /* cur_line is set again in finish_load */
    return 1;
}

static void finish_load(void)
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
    after_kernal(); /* ROM out again before after_load (code at $A000+) */
    finish_load();
    set_msg(ok ? "LOADED FROM FLOPPY" : "FILE TOO BIG, TRUNCATED");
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
     * 32 KB of bank 0; like mega65-libc's open(), use $0100 (the bottom of
     * the CPU stack page, far below the stack pointer). */
    strcpy((char *)0x0100, FILE_NAME);
    fd = sd_open((const char *)0x0100);
    if (fd < 0xFD) return fd;
    sd_error(fd == 0xFD ? "SD: SETNAME" : fd == 0xFE ? "SD: NO NOTES.MD" : "SD: OPEN NOTES.MD",
             hyppo_geterror());
    return 0xFF;
}

void sd_save(void)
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


/*
 * MEGA#Markdown v1.01 - the file browser (overlay 2, with format.c).
 * Copyright (c) 2027 retroCombs Media, LLC. MIT License (see LICENSE).
 */
#include "mm.h"

static uint8_t ask(const char *q)
{
    uint8_t k;
    status_line(q);
    flush_keys();
    k = wait_key();
    if (k >= 'A' && k <= 'Z') k += 32;
    return k;
}

/* ---- File browser ---------------------------------------------------------- */
static uint8_t is_md(const char *n)
{
    uint8_t l = (uint8_t)strlen(n);
    return l > 3 && n[l - 3] == '.' && (n[l - 2] | 32) == 'm' && (n[l - 1] | 32) == 'd';
}

static uint8_t sd_list(void)
{
    uint8_t fd, n = 0, l, a;
    char rec[32];
    fd = sd_opendir();
    if (fd == 0xFF) return 0xFF;
    while (n < 128 && sd_readdir(fd)) {
        l = PEEK(HYPPO_PAGE + 64);
        a = PEEK(HYPPO_PAGE + 85);
        if (l == 0 || l > 16 || (a & 0x1A) || PEEK(HYPPO_PAGE) == '.') continue;
        memcpy(rec, (const void *)HYPPO_PAGE, l);
        rec[l] = 0;
        lcopy((uint32_t)rec, FLIST + (uint16_t)n * 32, 32);
        n++;
    }
    sd_closedir(fd);
    return n;
}

static uint8_t name_entry(char *buf)
{
    uint8_t n = (uint8_t)strlen(buf), k;
    char line[40], *p;
    for (;;) {
        p = put_str(line, " NAME: ");
        p = put_str(p, buf);
        put_str(p, "_")[0] = 0;
        status_line(line);
        k = wait_key();
        if (k == 0x0D) return n > 0;
        if (k == 0x1B || k == 0x03) return 0;
        if (k == 0x14 && n) buf[--n] = 0;
        else if (k > 32 && k < 127 && k != '"' && k != ',' && k != ':' && n < 16) {
            buf[n++] = (char)k;
            buf[n] = 0;
        }
    }
}

/* ".md only" filter (M key), kept for the session (v1.01). */
static uint8_t md_only = 0;

/* Returns 1 with cur_name/cur_dev set, or 0 if cancelled. */
uint8_t files_ov(uint8_t save_as)
{
    uint8_t k, dev, n, all, sel = 0, first = 0, y, i, x;
    uint8_t vis[128];       /* list index of each shown entry */
    char rec[32], newname[17];
    k = ask(save_as ? " SAVE AS: [F]LOPPY  [S]D CARD  ESC" : " OPEN: [F]LOPPY  [S]D CARD  ESC");
    if (k == 'f') dev = 8;
    else if (k == 's') dev = 1;
    else return 0;
    status_line(" READING DIRECTORY...");
    all = dev == 8 ? floppy_dir() : sd_list();
    if (all == 0xFF) {
        if (!msg[0]) set_msg(dev == 8 ? "DISK: NO DRIVE 8" : "SD: NO DIRECTORY");
        return 0;
    }
    if (save_as && dev == 8) strcpy(newname, cur_name);
    for (;;) {
        for (n = 0, i = 0; i < all; i++) {
            lcopy(FLIST + (uint16_t)i * 32, (uint32_t)rec, 32);
            if (!md_only || is_md(rec)) vis[n++] = i;
        }
        if (n && sel >= n) sel = (uint8_t)(n - 1);
        if (sel < first) first = sel;
        if (n && sel >= first + TEXT_ROWS - 2) first = (uint8_t)(sel - (TEXT_ROWS - 3));
        clear_rows(TEXT_TOP, STATUS_ROW);
        draw_text_at(1, TEXT_TOP, dev == 8 ? "FLOPPY (UNIT 8)" : "SD CARD", 0);
        draw_text_at(cols == 80 ? 20 : 17, TEXT_TOP, md_only ? "[.md only: On]" : "[.md only: Off]", 0);
        row_colour(TEXT_TOP, COL_HEAD);
        if (!n) draw_text_at(2, TEXT_TOP + 2, md_only ? "(no .md files)" : "(no files)", 0);
        for (y = 0; y < TEXT_ROWS - 2 && first + y < n; y++) {
            i = (uint8_t)(first + y);
            lcopy(FLIST + (uint16_t)vis[i] * 32, (uint32_t)rec, 32);
            draw_text_at(2, (uint8_t)(TEXT_TOP + 2 + y), rec, 0);
            row_colour((uint8_t)(TEXT_TOP + 2 + y), is_md(rec) ? COL_HEAD : COL_TEXT);
            if (i == sel)
                for (x = 0; x < cols; x++) SCREEN[(uint16_t)(TEXT_TOP + 2 + y) * cols + x] |= 0x80;
        }
        if (save_as && dev == 8)
            status_line(cols == 80 ? " UP/DOWN  RETURN save  N new name  M .md only on/off  ESC"
                                   : " RETURN save N new M .md only ESC");
        else
            status_line(cols == 80 ? " UP/DOWN  RETURN choose  M .md only on/off  ESC cancel"
                                   : " UP/DN RETURN choose M .md only ESC");
        k = wait_key();
        if (k == 0x91 && sel) sel--;
        else if (k == 0x11 && sel + 1 < n) sel++;
        else if (k == 0x1B || k == 0x03) return 0;
        else if (k == 'm' || k == 'M') { md_only ^= 1; sel = 0; first = 0; }
        else if ((k == 'n' || k == 'N') && save_as && dev == 8) {
            if (!name_entry(newname)) continue;
            strcpy(cur_name, newname);
            cur_dev = 8;
            return 1;
        } else if (k == 0x0D && n) {
            lcopy(FLIST + (uint16_t)vis[sel] * 32, (uint32_t)rec, 32);
            rec[16] = 0;
            strcpy(cur_name, rec);
            cur_dev = dev;
            return 1;
        }
    }
}

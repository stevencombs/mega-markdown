/*
 * MEGA#Markdown v1.05 - the file browser (overlay 2; Format moved to the menu overlay in v1.03).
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
        a = PEEK(HYPPO_PAGE + 86); /* Hyppo attribute byte, dirent offset $56 */
        if (l == 0 || l > 16 || (a & 0x1A) || PEEK(HYPPO_PAGE) == '.') continue;
        memcpy(rec, (const void *)HYPPO_PAGE, l);
        rec[l] = 0;
        lcopy((uint32_t)rec, FLIST + (uint16_t)n * 32, 32);
        n++;
    }
    sd_closedir(fd);
    return n;
}

/* ".md only" filter (M key), kept for the session (v1.01). */
static uint8_t md_only = 0;

/* The file selector is a framed window over the editor, like Preferences
 * (v1.02). 80 columns: 56 wide; 40 columns: 38 wide. Rows: frame + title,
 * the device / filter header, FW_L file rows, a blank row, the key hint,
 * frame. The editor is redrawn when the window closes. */
#define FW_L 13
#define FW_H (FW_L + 5)
#define FW_Y (TEXT_TOP + (TEXT_ROWS - FW_H) / 2)

static uint8_t fw_x, fw_w;

#define fw_row(y, s, col) win_row(fw_x, fw_w, (y), (s), (col))

static uint8_t fw_close(uint8_t r)
{
    /* Dialogs and a false KERNAL touch can leave CHARPTR on the BASIC
     * charset. Put the editor font and screen pointers back first. */
    set_mode(cols);
    editor_vic_fix();
    editor_refresh();
    return r;
}

/* Returns 1 with cur_name/cur_dev set, or 0 if cancelled. Esc never
 * changes cur_name and never starts a save. */
uint8_t files_ov(uint8_t save_as)
{
    uint8_t k, dev, n, all, sel = 0, first = 0, y, i, click, hit, namelen = 0;
    uint8_t vis[128];       /* list index of each shown entry */
    uint16_t last_mx = 0xFFFF, last_my = 0xFFFF;
    char rec[32], newname[17], head[40], *p;
    k = ask(save_as ? " SAVE AS: [F]LOPPY  [S]D CARD  ESC" : " OPEN: [F]LOPPY  [S]D CARD  ESC");
    if (k == 'f') dev = 8;
    else if (k == 's') dev = 1;
    else return 0;
    status_line(" READING DIRECTORY...");
    all = dev == 8 ? floppy_dir() : sd_list();
    /* OpenROM in Xemu mounts the D81 on the F011 but KERNAL device 8
     * reports device not present. Read that image directly. A failed
     * KERNAL attempt leaves DIR FAILED / NO DRIVE 8 in msg; clear that
     * when the F011 listing succeeds so Esc does not look like a failure. */
    if (dev == 8 && all == 0xFF) {
        all = d81_dir();
        if (all != 0xFF) msg[0] = 0;
    }
    if (all == 0xFF) {
        if (!msg[0]) set_msg(dev == 8 ? "DISK: NO DRIVE 8" : "SD: NO DIRECTORY");
        return fw_close(0);
    }
    newname[0] = 0;
    if (save_as) {
        strcpy(newname, cur_name);
        namelen = (uint8_t)strlen(newname);
    }
    fw_w = cols == 80 ? 56 : 38;
    fw_x = (uint8_t)((cols - fw_w) / 2);
    status_line(save_as ? " SAVE AS" : " OPEN FILE");
    for (;;) {
        for (n = 0, i = 0; i < all; i++) {
            lcopy(FLIST + (uint16_t)i * 32, (uint32_t)rec, 32);
            if (!md_only || is_md(rec)) vis[n++] = i;
        }
        if (n && sel >= n) sel = (uint8_t)(n - 1);
        if (sel < first) first = sel;
        if (n && sel >= first + FW_L) first = (uint8_t)(sel - (FW_L - 1));
        win_open(fw_x, FW_Y, fw_w, FW_H, save_as ? " SAVE AS " : " OPEN FILE ");
        p = put_str(head, dev == 8 ? "FLOPPY (UNIT 8)" : "SD CARD");
        p = put_str(p, dev == 8 ? (cols == 80 ? "      " : " ") : (cols == 80 ? "              " : "         "));
        put_str(p, md_only ? "[.md only: On]" : "[.md only: Off]")[0] = 0;
        fw_row(FW_Y + 1, head, COL_HEAD);
        if (!n) fw_row(FW_Y + 2, md_only ? " (no .md files)" : " (no files)", COL_TEXT);
        for (y = 0; y < FW_L && first + y < n; y++) {
            i = (uint8_t)(first + y);
            lcopy(FLIST + (uint16_t)vis[i] * 32, (uint32_t)rec, 32);
            fw_row((uint8_t)(FW_Y + 2 + y), rec, is_md(rec) ? COL_HEAD : COL_TEXT);
            if (i == sel) win_inv(fw_x, fw_w, (uint8_t)(FW_Y + 2 + y));
        }
        if (save_as) {
            p = put_str(head, "NAME: ");
            p = put_str(p, newname);
            put_str(p, "_")[0] = 0;
            fw_row(FW_Y + FW_H - 3, head, COL_HEAD);
            fw_row(FW_Y + FW_H - 2, cols == 80 ? "[SAVE] [CANCEL]  type name"
                                               : "[SAVE] [CANCEL]", COL_HEAD);
        } else
            fw_row(FW_Y + FW_H - 2, cols == 80 ? "[OPEN] [CANCEL]  M .md"
                                               : "[OPEN] [CANCEL] M", COL_HEAD);
        k = 0;
        click = 0;
        for (;;) {
            uint8_t row, col;
            /* Keyboard first: Esc must cancel even if the mouse fire line
             * twitches while the key is scanned. */
            k = get_key();
            if (k) break;
            if (mouse_poll() && !PEEK(0xD610)) { click = 1; break; }
            if (mouse_on && (mouse_x != last_mx || mouse_y != last_my)) {
                last_mx = mouse_x;
                last_my = mouse_y;
                row = (uint8_t)(mouse_y >> 3);
                col = (uint8_t)(mouse_x / (cols == 80 ? 4 : 8));
                if (n && row >= FW_Y + 2 && row < FW_Y + 2 + FW_L &&
                    col > fw_x && col < fw_x + fw_w - 1) {
                    hit = (uint8_t)(first + (row - (FW_Y + 2)));
                    if (hit < n && hit != sel) { sel = hit; break; }
                }
            }
        }
        if (k == 0x1B || k == 0x03) return fw_close(0);
        if (click) {
            uint8_t row = (uint8_t)(mouse_y >> 3);
            uint8_t col = (uint8_t)(mouse_x / (cols == 80 ? 4 : 8));
            if (row == FW_Y + FW_H - 2 && col > fw_x && col < fw_x + fw_w - 1) {
                if (col < fw_x + 7) k = 0x0D;          /* [OPEN] / [SAVE] */
                else if (col < fw_x + 16) return fw_close(0); /* [CANCEL] */
                else if (col >= fw_x + fw_w - 4) {     /* > next page */
                    if (first + FW_L < n) first = (uint8_t)(first + FW_L);
                    if (sel < first) sel = first;
                    continue;
                } else if (col >= fw_x + fw_w - 7) {   /* < previous page */
                    first = first > FW_L ? (uint8_t)(first - FW_L) : 0;
                    if (sel >= first + FW_L) sel = (uint8_t)(first + FW_L - 1);
                    continue;
                }
            } else if (n && row >= FW_Y + 2 && row < FW_Y + 2 + FW_L &&
                       col > fw_x && col < fw_x + fw_w - 1) {
                hit = (uint8_t)(first + (row - (FW_Y + 2)));
                if (hit < n) {
                    if (save_as) {
                        sel = hit;
                        lcopy(FLIST + (uint16_t)vis[sel] * 32, (uint32_t)rec, 32);
                        rec[16] = 0;
                        strcpy(newname, rec);
                        namelen = (uint8_t)strlen(newname);
                        continue;
                    }
                    if (hit == sel) k = 0x0D;          /* second click opens */
                    else { sel = hit; continue; }
                }
            } else continue;
        }
        if (k == 0x91 && sel) sel--;
        else if (k == 0x11 && sel + 1 < n) sel++;
        else if ((k == 'm' || k == 'M') && !save_as) { md_only ^= 1; sel = 0; first = 0; }
        if (save_as && (k == 0x91 || k == 0x11) && n) {
            lcopy(FLIST + (uint16_t)vis[sel] * 32, (uint32_t)rec, 32);
            rec[16] = 0;
            strcpy(newname, rec);
            namelen = (uint8_t)strlen(newname);
        }
        else if (save_as && k == 0x14 && namelen) newname[--namelen] = 0;
        else if (save_as && k > 32 && k < 127 && k != '"' && k != ',' && k != ':' && namelen < 16) {
            newname[namelen++] = (char)k;
            newname[namelen] = 0;
        } else if (k == 0x0D && save_as && namelen) {
            strcpy(cur_name, newname);
            cur_dev = dev;
            return fw_close(1);
        } else if (k == 0x0D && n && !save_as) {
            lcopy(FLIST + (uint16_t)vis[sel] * 32, (uint32_t)rec, 32);
            rec[16] = 0;
            strcpy(cur_name, rec);
            cur_dev = dev;
            return fw_close(1);
        }
    }
}

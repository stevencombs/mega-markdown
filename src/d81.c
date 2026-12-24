/*
 * MEGA#Markdown v0.7 Beta - D81 access through the F011 when KERNAL
 * device 8 is not present (OpenROM in Xemu still mounts the image there).
 * Copyright (c) 2027 retroCombs Media, LLC. MIT License (see LICENSE).
 */
#include "mm.h"

/* Logical D81: tracks 1-80, sectors 0-39, 256 bytes. The F011 buffer is
 * 512 bytes and holds two logical sectors. Track register is track-1;
 * sector register is sector/2+1. scratch[0..255] is the sector image;
 * scratch[256..511] holds the previous sector while a file is written. */
#define DBUF 0xFFD6C00UL
#define sec scratch
#define prev (scratch + 256)

static uint8_t fdc_wait(void)
{
    uint16_t guard = 0;
    while (PEEK(0xD082) & 0x80) {
        if (++guard == 0) return 0;
    }
    return (PEEK(0xD082) & 0x18) == 0;
}

static uint8_t d81_rw(uint8_t track, uint8_t sector, uint8_t write)
{
    if (track < 1 || track > 80 || sector > 39) return 0;
    POKE(0xD689, PEEK(0xD689) & 0x7F);
    POKE(0xD080, 0x60);
    POKE(0xD084, (uint8_t)(track - 1));
    POKE(0xD085, (uint8_t)((sector >> 1) + 1));
    POKE(0xD086, 0);
    POKE(0xD081, 0x01);
    POKE(0xD081, write ? 0x80 : 0x40);
    return fdc_wait();
}

static uint8_t d81_get(uint8_t track, uint8_t sector)
{
    if (!d81_rw(track, sector, 0)) return 0;
    lcopy(DBUF + ((uint16_t)(sector & 1) << 8), (uint32_t)sec, 256);
    return 1;
}

static uint8_t d81_put(uint8_t track, uint8_t sector)
{
    if (!d81_rw(track, sector, 0)) return 0;
    lcopy((uint32_t)sec, DBUF + ((uint16_t)(sector & 1) << 8), 256);
    return d81_rw(track, sector, 1);
}

static uint8_t name_eq(const uint8_t *ent)
{
    uint8_t i, c;
    for (i = 0; i < 16; i++) {
        c = ent[5 + i] == 0xA0 ? 0 : (uint8_t)(ent[5 + i] & 0x7F);
        if (cur_name[i] == 0) return c == 0;
        if (c != ((uint8_t)cur_name[i] & 0x7F)) return 0;
    }
    return cur_name[16] == 0;
}

static uint8_t find_t, find_s, find_slot, find_dt, find_ds;

/* Find cur_name, or if want_free find an empty directory slot.
 * Returns 1 when the requested slot is found. */
static uint8_t dir_find(uint8_t want_free)
{
    uint8_t t = 40, s = 3, n, slot, i, c;
    for (n = 0; n < 40 && t; n++) {
        if (!d81_get(t, s)) return 0;
        for (slot = 0; slot < 8; slot++) {
            uint8_t *e = sec + slot * 32;
            if (want_free) {
                if ((e[2] & 0x80) == 0) {
                    find_t = t; find_s = s; find_slot = slot;
                    return 1;
                }
            } else if ((e[2] & 0x80) && name_eq(e)) {
                find_t = t; find_s = s; find_slot = slot;
                find_dt = e[3]; find_ds = e[4];
                return 1;
            }
        }
        if (sec[0] == 0) break;
        t = sec[0];
        s = sec[1];
    }
    (void)i; (void)c;
    return 0;
}

uint8_t d81_present(void)
{
    return d81_get(40, 3);
}

void d81_load(void)
{
    uint8_t t, s, n, ok = 1;
    if (!dir_find(0)) {
        set_msg("DISK: FILE NOT FOUND");
        return;
    }
    buf_reset();
    t = find_dt;
    s = find_ds;
    while (t) {
        if (!d81_get(t, s)) { ok = 0; break; }
        n = sec[0] ? 254 : (sec[1] >= 2 ? (uint8_t)(sec[1] - 1) : 0);
        if (n && !io_load_block(sec + 2, n)) { ok = 0; break; }
        if (sec[0] == 0) break;
        t = sec[0];
        s = sec[1];
    }
    io_finish_load();
    cur_dev = 8;
    set_msg(ok ? "LOADED FROM FLOPPY" : "FILE TOO BIG, TRUNCATED");
}

static uint8_t bam_sec(uint8_t track) { return track <= 40 ? 1 : 2; }
static uint8_t bam_off(uint8_t track)
{
    return (uint8_t)(16 + (track <= 40 ? track - 1 : track - 41) * 6);
}

static uint8_t bam_mark(uint8_t track, uint8_t sector, uint8_t free)
{
    uint8_t *e, mask;
    if (!d81_get(40, bam_sec(track))) return 0;
    e = sec + bam_off(track);
    mask = (uint8_t)(1 << (sector & 7));
    if (free) {
        if ((e[1 + (sector >> 3)] & mask) == 0) {
            e[1 + (sector >> 3)] |= mask;
            e[0]++;
        }
    } else {
        if ((e[1 + (sector >> 3)] & mask) == 0) return 0;
        e[1 + (sector >> 3)] &= (uint8_t)~mask;
        e[0]--;
    }
    return d81_put(40, bam_sec(track));
}

static uint8_t bam_alloc(uint8_t *track, uint8_t *sector)
{
    uint8_t t, s, mask;
    for (t = 1; t <= 80; t++) {
        if (t == 40) continue;
        if (!d81_get(40, bam_sec(t))) return 0;
        if (sec[bam_off(t)] == 0) continue;
        for (s = 0; s < 40; s++) {
            mask = (uint8_t)(1 << (s & 7));
            if (sec[bam_off(t) + 1 + (s >> 3)] & mask) {
                if (!bam_mark(t, s, 0)) return 0;
                *track = t;
                *sector = s;
                return 1;
            }
        }
    }
    return 0;
}

static void free_chain(uint8_t t, uint8_t s)
{
    uint8_t nt, ns, guard = 0;
    while (t && guard++ < 220) {
        if (!d81_get(t, s)) return;
        nt = sec[0];
        ns = sec[1];
        bam_mark(t, s, 1);
        t = nt;
        s = ns;
    }
}

void d81_save(void)
{
    uint32_t pos = 0, len = text_len();
    uint8_t nt, ns, first_t = 0, first_s = 0, prev_t = 0, prev_s = 0;
    uint8_t i, c;
    uint16_t blocks = 0;

    if (dir_find(0)) {
        free_chain(find_dt, find_ds);
        if (d81_get(find_t, find_s)) {
            memset(sec + find_slot * 32, 0, 32);
            d81_put(find_t, find_s);
        }
    }

    for (;;) {
        if (!bam_alloc(&nt, &ns)) {
            set_msg("DISK: DISK FULL");
            return;
        }
        if (!first_t) { first_t = nt; first_s = ns; }
        if (prev_t) {
            memcpy(sec, prev, 256);
            sec[0] = nt;
            sec[1] = ns;
            if (!d81_put(prev_t, prev_s)) goto fail;
        }
        memset(sec, 0, 256);
        i = 2;
        while (i < 255 && pos < len) {
            c = char_at(pos++);
            if (c == '\n' && prefs.crlf && i < 254) sec[i++] = '\r';
            if (i < 255) sec[i++] = c;
        }
        sec[0] = 0;
        sec[1] = (uint8_t)(i - 1);
        memcpy(prev, sec, 256);
        prev_t = nt;
        prev_s = ns;
        blocks++;
        if (pos >= len) {
            if (!d81_put(nt, ns)) goto fail;
            break;
        }
    }

    if (!dir_find(1)) {
        set_msg("DISK: DIRECTORY FULL");
        return;
    }
    if (!d81_get(find_t, find_s)) goto fail;
    {
        uint8_t *e = sec + find_slot * 32;
        memset(e, 0, 32);
        e[2] = 0x81;
        e[3] = first_t;
        e[4] = first_s;
        for (i = 0; i < 16; i++) e[5 + i] = cur_name[i] ? (uint8_t)cur_name[i] : 0xA0;
        e[30] = (uint8_t)blocks;
        e[31] = (uint8_t)(blocks >> 8);
    }
    if (!d81_put(find_t, find_s)) goto fail;
    dirty = 0;
    cur_dev = 8;
    recover_mark_clean();
    sound(2);
    set_msg("SAVED TO FLOPPY");
    return;
fail:
    set_msg("DISK: SAVE FAIL");
}

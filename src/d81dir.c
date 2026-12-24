/*
 * MEGA#Markdown v0.7 Beta - D81 directory read through the F011.
 * Lives in the file-browser overlay so the browser can list the disk
 * without replacing its own code.
 * Copyright (c) 2027 retroCombs Media, LLC. MIT License (see LICENSE).
 */
#include "mm.h"

#define DBUF 0xFFD6C00UL
#define sec scratch

static uint8_t fdc_wait(void)
{
    uint16_t guard = 0;
    while (PEEK(0xD082) & 0x80) {
        if (++guard == 0) return 0;
    }
    return (PEEK(0xD082) & 0x18) == 0;
}

static uint8_t d81_get(uint8_t track, uint8_t sector)
{
    if (track < 1 || track > 80 || sector > 39) return 0;
    POKE(0xD689, PEEK(0xD689) & 0x7F);
    POKE(0xD080, 0x60);
    POKE(0xD084, (uint8_t)(track - 1));
    POKE(0xD085, (uint8_t)((sector >> 1) + 1));
    POKE(0xD086, 0);
    POKE(0xD081, 0x01);
    POKE(0xD081, 0x40);
    if (!fdc_wait()) return 0;
    lcopy(DBUF + ((uint16_t)(sector & 1) << 8), (uint32_t)sec, 256);
    return 1;
}

uint8_t d81_dir(void)
{
    uint8_t t = 40, s = 3, n, slot, i, c, count = 0;
    char rec[17];
    for (n = 0; n < 40 && t && count < 128; n++) {
        if (!d81_get(t, s)) {
            set_msg("DISK: D81 READ FAILED");
            return 0xFF;
        }
        for (slot = 0; slot < 8 && count < 128; slot++) {
            uint8_t *e = sec + slot * 32;
            if ((e[2] & 0x80) == 0) continue;
            for (i = 0; i < 16; i++) {
                c = e[5 + i];
                rec[i] = c == 0xA0 ? 0 : (char)(c & 0x7F);
                if (c == 0xA0) break;
            }
            rec[16] = 0;
            if (!rec[0]) continue;
            lcopy((uint32_t)rec, FLIST + (uint16_t)count * 32, 17);
            count++;
        }
        if (sec[0] == 0) break;
        t = sec[0];
        s = sec[1];
    }
    return count;
}

/* MEGA#Markdown linker script: the llvm-mos mega65 link.ld with the C soft
 * stack moved below $A000. The stock script puts it at $D000 (growing down
 * into $C000-$CFFF), but the MEGA65 KERNAL needs its ROM mapped at
 * $C000-$CFFF, and BASIC's at $A000-$BFFF, while it runs. */
__basic_zp_start = 0x0002;
__basic_zp_end = 0x0090;

MEMORY {
    /* Program + data in $2001-$97FF; soft stack $9800-$9FFF (grows down). */
    ram (rw) : ORIGIN = 0x2001, LENGTH = 0x77ff
}

INCLUDE commodore.ld

INPUT(unmap-basic.o)

__stack = 0xa000;

OUTPUT_FORMAT {
    SHORT(0x2001)
    TRIM(ram)
}

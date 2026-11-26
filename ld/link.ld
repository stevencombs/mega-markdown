/* MEGA#Markdown linker script: the llvm-mos mega65 link.ld with the C soft
 * stack moved below $A000 and a second code region at $A000-$CFFF.
 *
 * The llvm-mos start-up code (unmap-basic) maps RAM at $A000-$CFFF while
 * we run. The MEGA65 KERNAL needs its ROM mapped there while it runs, so
 * io.c maps it back in (kernal_enter) only around KERNAL calls, and code
 * that runs then (io.c, video.c, buffer.c, sys.s, libc) stays in the low
 * region. Modules marked HI_CODE (see mm.h) go to $A000-$CFFF.
 *
 * The PRG is one contiguous file from $2001: the low region (padded), the
 * 1 KB stack area (zeros) and the high region, so a plain LOAD/RUN of the
 * single file puts everything in place. */
__basic_zp_start = 0x0002;
__basic_zp_end = 0x0090;

MEMORY {
    /* Program + constants in $2001-$9DFF; soft stack $9E00-$9FFF (512 bytes, grows
     * down). llvm-mos keeps most locals in static frames, not on this stack. */
    ram (rw) : ORIGIN = 0x2001, LENGTH = 0x7dff
    stk (rw) : ORIGIN = 0x9e00, LENGTH = 0x0200
    hi  (rx) : ORIGIN = 0xa000, LENGTH = 0x3000
    /* Variables: $1600-$1FFF, which the MEGA65 User's Guide (memory
     * chapter) lists as free for programs ($1600-$1EFF always; $1F00-$1FFF
     * when the BASIC bitmap graphics system is not used). */
    vars (rw) : ORIGIN = 0x1600, LENGTH = 0x0a00
}

/* commodore.ld from the llvm-mos SDK, with the writeable sections in the
 * vars region instead of after the code. */
__rc0 = __basic_zp_start;
INCLUDE imag-regs.ld
__basic_zp_size = __basic_zp_end - __basic_zp_start;
MEMORY { zp : ORIGIN = __rc31 + 1, LENGTH = __basic_zp_end - (__rc31 + 1) }
INPUT(basic-header.o)
REGION_ALIAS("c_readonly", ram)
REGION_ALIAS("c_writeable", vars)

SECTIONS {
    .basic_header : { *(.basic_header) }
    INCLUDE c.ld
    .hitext : { *(.hitext .hitext.*) *(.hirodata .hirodata.*) } >hi
}

INPUT(unmap-basic.o)

__stack = 0xa000; /* soft stack: 512 bytes at $9E00-$9FFF, see MEMORY */
__hi_end = ADDR(.hitext) + SIZEOF(.hitext);

OUTPUT_FORMAT {
    SHORT(0x2001)
    FULL(ram)
    FULL(stk)
    TRIM(hi)
}

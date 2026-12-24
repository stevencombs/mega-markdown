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
/* llvm-mos may use $02-$7F only. $80-$FF is live BASIC 65 / KERNAL / IRQ
 * zero page on ROM V920413. The SDK default -mlto-zp=110 fills through $8F;
 * build.sh passes -mlto-zp=94 so the compiler stops at $80. $FC-$FF hold
 * the 28-bit VIC-IV scratch pointer, saved and restored around each access. */
__basic_zp_end = 0x0080;

MEMORY {
    /* Program + constants in $2001-$9DFF; soft stack $9E00-$9FFF (512 bytes, grows
     * down). llvm-mos keeps most locals in static frames, not on this stack. */
    ram (rw) : ORIGIN = 0x2001, LENGTH = 0x7e4f
    /* KERNAL zero-page wrappers. Copied here from the PRG tail at startup. */
    kwrap (rw) : ORIGIN = 0x0400, LENGTH = 0x0400
    stk (rw) : ORIGIN = 0x9e50, LENGTH = 0x01b0
    hi  (rx) : ORIGIN = 0xa000, LENGTH = 0x19d0
    /* Overlay window $B9D0-$CFFF: overlays run here (ovl.c). $B800-$B9CF
     * stays resident so the low region can spare a little code. */
    ovw (rx) : ORIGIN = 0xb9d0, LENGTH = 0x1630
    /* Store image from $B800 (v1.03: may run past $FFFF; 24 KB max, bank 1
     * $12000-$17FFF below the file list at $18000): the font and the
     * overlay images, as main() needs them in bank 1. tools/packstore.py
     * writes it compressed into the PRG right after the hi code (__hi_end;
     * must end by $F6FF, see below). BASIC 65
     * DLOAD puts a PRG anywhere in BASIC program text ($2001-$F6FF, User's
     * Guide memory map) into bank-0 RAM, also under I/O and the KERNAL.
     * main() copies the store to bank 1 ($12000+, BASIC arrays/strings,
     * unused while we run) before anything runs in the window. */
    store (r) : ORIGIN = 0xb800, LENGTH = 0x7000
    /* Variables: $1600-$1FFF, which the MEGA65 User's Guide (memory
     * chapter) lists as free for programs ($1600-$1EFF always; $1F00-$1FFF
     * when the BASIC bitmap graphics system is not used). */
    vars (rw) : ORIGIN = 0x1600, LENGTH = 0x0800
    /* v1.04 (M2): overlay static frames, one window per overlay (they share
     * $1F00-$1FFF; see SECTIONS) */
    ovfp (rw) : ORIGIN = 0x1f00, LENGTH = 0x0100
    ovfu (rw) : ORIGIN = 0x1f00, LENGTH = 0x0100
    ovfm (rw) : ORIGIN = 0x1f00, LENGTH = 0x0100
    /* $1E00-$1EFF: Hyppo transfer page (file names, dirents; mm.h HYPPO_PAGE) */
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
    /* Overlays: preview.o and ui.o are built without LTO so all of their
     * code and constants (string literals too) land in their overlay. */
    /* v1.03: the font first (its address must stay 16-bit), then the four
     * overlays; the store image may run past $FFFF (offsets: __ov?_off). */
    .fontd 0xb800 : AT(0xb800) { *(.store.font) } >store
    .ovp 0xb9d0 : AT(LOADADDR(.fontd) + SIZEOF(.fontd)) { *preview.o(.text .text.* .rodata .rodata.* .hitext .hitext.*) } >ovw
    .ovu 0xb9d0 : AT(LOADADDR(.ovp) + SIZEOF(.ovp)) { *ui.o(.text .text.* .rodata .rodata.* .hitext .hitext.*) } >ovw
    .ovx 0xb9d0 : AT(LOADADDR(.ovu) + SIZEOF(.ovu)) { *files.o(.text .text.* .rodata .rodata.* .hitext .hitext.*) *d81dir.o(.text .text.* .rodata .rodata.* .hitext .hitext.*) } >ovw
    /* v1.03: drop-down menus + Format + MEGA+cursor jumps (menus.o, format.o) */
    .ovm 0xb9d0 : AT(LOADADDR(.ovx) + SIZEOF(.ovx)) { *menus.o(.text .text.* .rodata .rodata.* .hitext .hitext.*) *format.o(.text .text.* .rodata .rodata.* .hitext .hitext.*) } >ovw
    /* F011 D81 load/save, used when KERNAL device 8 is not present. */
    .ovd 0xb9d0 : AT(LOADADDR(.ovm) + SIZEOF(.ovm)) { *d81.o(.text .text.* .rodata .rodata.* .hitext .hitext.*) } >ovw
    /* v1.04 (M2): static call frames of the -fnonreentrant overlay objects.
     * Only one overlay runs at a time and none of them keeps anything in its
     * frames between calls, so they share $1F00-$1FFF (free for programs
     * that do not use the BASIC bitmap graphics system: MEGA65 User's Guide,
     * memory chapter). The variables region below keeps its headroom. */
    .ovpf (NOLOAD) : { *preview.o(.noinit .noinit.*) } >ovfp
    .ovuf (NOLOAD) : { *ui.o(.noinit .noinit.*) } >ovfu
    .ovmf (NOLOAD) : { *format.o(.noinit .noinit.*) *menus.o(.noinit .noinit.*) } >ovfm
    /* The 20-byte DMA list lives in normal RAM. $1600-$1DFF has no room
     * left once that list leaves zero page. */
    .dmalist (NOLOAD) : { *(.bss.dmalist) } >ram
    .kwrap : { *(.kwrap) } >ram
    .kbrk : { KEEP(*(.kbrk)) } >ram
    .kwrapbss 0x16C0 (NOLOAD) : { *(.bss.kwrap) *(.bss.setlfs_sa) } >vars
    /* 512-byte sector buffer. Moved out of $1700 so non-LTO io.c fits
     * below the Hyppo page. $0600 is page-aligned and inside the first 32 KB. */
    .scratch 0x0600 (NOLOAD) : { *(.bss.scratch) } >kwrap
    /* llvm-mos zero page saved across KERNAL calls. $1635-$16FF is the
     * gap before the 256-byte-aligned scratch buffer at $1700. */
    .zpswap 0x1640 (NOLOAD) : { *(.bss.zpswap) } >vars
    INCLUDE c.ld
    .hitext : { *(.hitext .hitext.*) *(.hirodata .hirodata.*) } >hi
}
__ovp_lma = LOADADDR(.ovp);
__ovp_size = SIZEOF(.ovp);
__ovu_lma = LOADADDR(.ovu);
__ovu_size = SIZEOF(.ovu);
__ovx_lma = LOADADDR(.ovx);
__ovx_size = SIZEOF(.ovx);
__ovm_lma = LOADADDR(.ovm);
__ovm_size = SIZEOF(.ovm);
__ovd_lma = LOADADDR(.ovd);
__ovd_size = SIZEOF(.ovd);
__ovp_off = __ovp_lma - 0xb800;
__ovu_off = __ovu_lma - 0xb800;
__ovx_off = __ovx_lma - 0xb800;
__ovm_off = __ovm_lma - 0xb800;
__ovd_off = __ovd_lma - 0xb800;
__store_end = LOADADDR(.ovd) + SIZEOF(.ovd);
__store_len = __store_end - 0xb800;
ASSERT(SIZEOF(.ovp) <= 0x1630, "preview overlay larger than the window")
ASSERT(SIZEOF(.ovu) <= 0x1630, "ui overlay larger than the window")
ASSERT(SIZEOF(.ovx) <= 0x1630, "ovx overlay larger than the window")
ASSERT(SIZEOF(.hitext) <= 0x19d0, "hi code past $B9CF")
ASSERT(SIZEOF(.ovm) <= 0x1630, "menu overlay larger than the window")
ASSERT(SIZEOF(.ovd) <= 0x1630, "d81 overlay larger than the window")
ASSERT(SIZEOF(.ovpf) <= 0x100 && SIZEOF(.ovuf) <= 0x100 && SIZEOF(.ovmf) <= 0x100, "overlay frames past $1FFF")
ASSERT(ADDR(.noinit) + SIZEOF(.noinit) <= 0x1e00, "variables past $1DFF (Hyppo page at $1E00)")
ASSERT(ADDR(.zp) + SIZEOF(.zp) <= 0x80, "llvm-mos zero page overlaps BASIC 65 $80-$FF")
ASSERT(dmalist >= 0x0100, "DMA list must sit outside zero page")
ASSERT(ADDR(.zpswap) + SIZEOF(.zpswap) <= 0x1700, "zero-page swap buffer hits the scratch buffer")
ASSERT(__store_len <= 0x7000, "store image past bank 1 $18FFF (FLIST is at $19000)")

INPUT(unmap-basic.o)

__stack = 0xa000; /* soft stack: 496 bytes at $9E10-$9FFF, see MEMORY */
__hi_end = ADDR(.hitext) + SIZEOF(.hitext);

OUTPUT_FORMAT {
    SHORT(0x2001)
    FULL(ram)
    FULL(stk)
    TRIM(hi)   /* v1.03: the compressed store follows the hi code (packstore.py) */
}

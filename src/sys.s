; Small assembly helpers for MEGA#Markdown (llvm-mos, 45GS02).

; uint16_t hyppo_writefile(void)
; Hyppo DOS trap $1C (writefile, dos.asm in mega65-core): writes the 512-byte
; SD sector buffer ($FFD6E00) over the current sector of the open file and
; advances. It only overwrites sectors inside the file's existing length
; (dos_updatereturnsize fails once the bytes remaining reach 0, so a 0-byte
; file fails at once). Returns the number of file bytes that sector covered
; (512, or less for the last sector), or 0 on failure / end of file.
.global hyppo_writefile
.section .text.hyppo_writefile,"ax",@progbits
hyppo_writefile:
	lda #$1C
	sta $D640
	clv
	bcc hw_fail
	txa
	pha
	tya
	tax
	pla
	rts
hw_fail:
	lda #0
	ldx #0
	rts

; uint8_t hyppo_geterror(void): Hyppo trap $38 (geterrorcode), the last
; DOS error code.
.global hyppo_geterror
.section .text.hyppo_geterror,"ax",@progbits
hyppo_geterror:
	lda #$38
	sta $D640
	clv
	rts

; uint8_t sd_open(const char *name)
; setname ($2E) + findfile ($34) + openfile ($18), checking the carry after
; each one. The mega65-libc open() does not check openfile's carry, so a
; failed open (for example a 0-byte file with no cluster) came back as a
; "file descriptor" and the write then failed. Returns the file descriptor,
; or $FD (setname failed), $FE (findfile failed: no such file) or $FF
; (openfile failed); call hyppo_geterror for the reason. The name must
; start on a page boundary in the bottom 32 KB of bank 0: setname uses Y as
; the page and ignores X (hypervisor_setup_copy_region in mega65-core).
.global sd_open
.section .text.sd_open,"ax",@progbits
sd_open:
	ldx __rc2
	ldy __rc3
	lda #$2E
	sta $D640
	clv
	bcc so_fail_name
	lda #$34
	sta $D640
	clv
	bcc so_fail_find
	lda #$18
	sta $D640
	clv
	bcc so_fail_open
	rts
so_fail_name:
	lda #$FD
	rts
so_fail_find:
	lda #$FE
	rts
so_fail_open:
	lda #$FF
	rts

; uint16_t hyppo_readfile(void)
; Hyppo DOS trap $1A (readfile): reads the next sector of the open file
; into the SD sector buffer ($FFD6E00). Returns the byte count (0 at end
; of file or on error).
.global hyppo_readfile
.section .text.hyppo_readfile,"ax",@progbits
hyppo_readfile:
	lda #$1A
	sta $D640
	clv
	bcc hr_fail
	txa
	pha
	tya
	tax
	pla
	rts
hr_fail:
	lda #0
	ldx #0
	rts

; void kernal_enter(void) / void kernal_leave(void)
; The llvm-mos start-up code (unmap-basic) sets $01=$3E and $D030=$44,
; which unmaps the ROM at $C000-$CFFF and $A000-$BFFF. The MEGA65 KERNAL
; jumps into $C000-$CFFF code (and its BRK vector, $0316, points at $CE26),
; so calling it in that state runs RAM and hangs. kernal_enter restores the
; mapping BASIC had when it started us ($01=$3F, $D030=$64, the values the
; llvm-mos exit code puts back) before any KERNAL call. kernal_leave puts
; $01 and $D030 back, with the $D030 ROM-map bits cleared. After a return
; to BASIC, $D030 is $64: restoring that maps ROM at $C000, overlay strings
; read as ROM, and prompts draw blank. The KERNAL can also leave MAP set,
; so kernal_leave clears MAP before it writes $D030. Interrupts stay off;
; the KERNAL may enable them itself.
.global kernal_enter
.section .text.kernal_enter,"ax",@progbits
kernal_enter:
	sei
	lda $01
	sta saved_01
	lda $D030
	sta saved_d030
	lda #$3F
	sta $01
	lda #$64
	sta $D030
	rts

.global kernal_leave
.section .text.kernal_leave,"ax",@progbits
kernal_leave:
	sei
	; A KERNAL call can leave the 45GS02 MAP registers set, so a 16-bit
	; store to $D030 misses the banking register and ROM stays mapped at
	; $C000. Clear MAP, put $01 back, then unmap ROM.
	lda #0
	tax
	tay
	taz
	map
	eom
	lda saved_01
	sta $01
	lda saved_d030
	and #$47           ; ROM8/ROMA/ROMC/ROME off; keep PAL, CRAM2K, CROM9
	sta rom_d030
	sta $D030
	rts

.global rom_d030
.section .bss.rom_d030,"aw",@nobits
rom_d030:
	.byte 0

.section .bss.kernal_saved,"aw",@nobits
saved_01:
	.byte 0
saved_d030:
	.byte 0

; void kernal_setbnk00(void): KERNAL SETBNK ($FF6B) with A=0 (data bank)
; and X=0 (file name bank).
.global kernal_setbnk00
.section .text.kernal_setbnk00,"ax",@progbits
kernal_setbnk00:
	lda #0
	ldx #0
	jmp $FF6B

; void irq_off(void) / void irq_on(void)
.global irq_off
.section .text.irq_off,"ax",@progbits
irq_off:
	sei
	rts

.global irq_on
.section .text.irq_on,"ax",@progbits
irq_on:
	cli
	rts

; void boot_save(void)
; Capture the VIC-IV charset pointer (all four bytes, including the megabyte
; in $D06B) and the CPU speed register before the editor replaces them.
; CHARPTR must be written back after CINT: CINT's hot-register writes
; recompute the pointer, and a hardcoded $2D000 garbles the font on real
; hardware where the charset lives in WOM at $FF7E000.
.global boot_save
.section .text.boot_save,"ax",@progbits
boot_save:
	lda $00
	sta saved_00
	lda $D068
	sta saved_chr
	lda $D069
	sta saved_chr+1
	lda $D06A
	sta saved_chr+2
	lda $D06B
	sta saved_chr+3
	lda $D060
	sta saved_scrn
	lda $D061
	sta saved_scrn+1
	lda $D062
	sta saved_scrn+2
	lda $D063
	sta saved_scrn+3
	lda $D031
	sta saved_d031
	rts

.section .bss.boot_saved,"aw",@nobits
saved_00:
	.byte 0
saved_chr:
	.byte 0, 0, 0, 0
saved_scrn:
	.byte 0, 0, 0, 0
saved_d031:
	.byte 0

; void basic_leave(void)
; Put the MEGA65 back into a state BASIC 65 can use: sprites off, SPRPTR16
; off, hot registers on, KERNAL/BASIC ROM mapped, IOINIT+CINT, then the
; boot CHARPTR / screen pointer / $D031 when those reads were valid, and
; the boot CPU speed. The caller returns to BASIC through llvm-mos
; save-basic (exit), which restores ZP and the hardware stack.
.global basic_leave
.section .text.basic_leave,"ax",@progbits
basic_leave:
	sei
	cld
	lda #0
	sta $D015          ; sprites off
	sta $D418          ; SID volume off
	sta $D057          ; sprite 64-pixel width off
	sta $D01B          ; sprite/text priority
	lda #$47           ; VIC-IV knock
	sta $D02F
	lda #$53
	sta $D02F
	lda $D06E
	and #$7F           ; SPRPTR16 off
	sta $D06E
	lda $D05D
	ora #$80           ; hot registers on, so CINT's VIC-II writes stick
	sta $D05D
	lda #$3F
	sta $01
	lda #$64
	sta $D030
	jsr $FF84          ; IOINIT
	jsr $FF81          ; CINT
	lda #$47           ; CINT may leave VIC-IV; knock again before CHARPTR
	sta $D02F
	lda #$53
	sta $D02F
	; If boot_save ran before VIC-IV was knocked, these reads are open bus
	; ($F0/$F6/$FF). Restoring them blanks the screen, so keep CINT's values.
	lda saved_d031
	cmp #$FF
	beq bs_scrn
	cmp #$F0
	beq bs_scrn
	sta $D031
bs_scrn:
	lda saved_scrn
	cmp #$F0
	beq bs_chr0
	cmp #$F6
	beq bs_chr0
	sta $D060
	lda saved_scrn+1
	sta $D061
	lda saved_scrn+2
	sta $D062
	lda saved_scrn+3
	sta $D063
bs_chr0:
	lda saved_chr
	cmp #$F0
	bne bs_chr
	lda saved_chr+1
	cmp #$F0
	beq bs_speed
bs_chr:
	lda saved_chr
	sta $D068
	lda saved_chr+1
	sta $D069
	lda saved_chr+2
	sta $D06A
	lda saved_chr+3
	sta $D06B
bs_speed:
	lda saved_00
	sta $00
	lda #$3F
	sta $01
	lda #$64
	sta $D030
	rts

; uint8_t sd_opendir(void): Hyppo trap $12 (opendir, dos.asm) on the
; current directory. Returns the file descriptor, or $FF on failure.
.global sd_opendir
.section .text.sd_opendir,"ax",@progbits
sd_opendir:
	lda #$12
	sta $D640
	clv
	bcc sod_fail
	rts
sod_fail:
	lda #$FF
	rts

; uint8_t sd_readdir(uint8_t fd): Hyppo trap $14 (readdir) with X = fd and
; Y = $1E, so the dirent (long name at +0, its length at +64, length at
; +81, attributes at +85; see mega65-libc dirent.s) lands at $1E00 (mm.h HYPPO_PAGE).
; Returns 1, or 0 at the end of the directory.
.global sd_readdir
.section .text.sd_readdir,"ax",@progbits
sd_readdir:
	tax
	ldy #$1E
	lda #$14
	sta $D640
	clv
	lda #0
	bcc srd_end
	lda #1
srd_end:
	rts

; void sd_closedir(uint8_t fd): Hyppo trap $16 (closedir).
.global sd_closedir
.section .text.sd_closedir,"ax",@progbits
sd_closedir:
	tax
	lda #$16
	sta $D640
	clv
	rts

; void store_unpack(void)   (v1.01; v1.04: ZX0)
; Unpack the compressed store (tools/packstore.py: "MMZ" at __hi_end, then a
; ZX0 v2 stream) from bank-0 RAM at __hi_end + 3 into bank 1 at $12000
; (STORE_BANK). 32-bit [zp],z pointers read the RAM under I/O and the
; KERNAL as DLOAD filled it; back references read the bank-1 output. The
; stream ends with its own end marker (offset MSB 256).
; ZX0 format by Einar Saukas (BSD-3-Clause, https://github.com/einar-saukas/ZX0);
; this decoder is a new 45GS02 implementation of the format, written for
; MEGA#Markdown.
; rc2-3 last offset, rc4-7 source, rc8-11 destination, rc12-15 match
; source, rc16-17 length / gamma value, rc18 bit buffer, rc19 1 = inverted
; gamma data bits (the offset MSB).
.global store_unpack
; v1.04: runs once at start-up with RAM at $A000 (never under the KERNAL), so it
; lives in the hi region and leaves the low region for resident code.
.section .hitext.store_unpack,"ax",@progbits
store_unpack:
	lda #mos16lo(__hi_end+3)   ; the store follows the hi code
	sta __rc4
	lda #mos16hi(__hi_end+3)
	sta __rc5
	lda #0
	sta __rc6
	sta __rc7
	sta __rc8
	sta __rc11
	sta __rc3
	lda #$20
	sta __rc9
	lda #$01
	sta __rc10
	sta __rc2                  ; last offset = 1
	lda #$80                   ; empty bit buffer (sentinel only)
	sta __rc18
	ldz #0
zx_lit:
	jsr zx_gamma
zx_litl:
	jsr su_get
	jsr su_put
	jsr zx_declen
	bne zx_litl
	jsr zx_bit
	bcs zx_new
	jsr zx_gamma               ; copy from the last offset
	jsr zx_copy
	jsr zx_bit
	bcc zx_lit
zx_new:
	lda #1
	jsr zx_gam_a               ; offset MSB, inverted data bits
	lda __rc17
	bne zx_done                ; 256 = end of stream
	lda __rc16
	lsr a
	sta __rc3
	lda #0
	ror a
	sta __rc2                  ; rc3:rc2 = MSB * 128
	jsr su_get
	lsr a                      ; C = first bit of the length gamma
	php
	sta __rc12
	sec
	lda __rc2
	sbc __rc12
	sta __rc2
	lda __rc3
	sbc #0
	sta __rc3                  ; offset = MSB * 128 - (LSB >> 1)
	plp
	lda #0
	sta __rc19
	jsr zx_gam_c
	inc __rc16                 ; length + 1
	bne zx_n1
	inc __rc17
zx_n1:
	jsr zx_copy
	jsr zx_bit
	bcs zx_new
	bra zx_lit
zx_done:
	rts
; Interlaced Elias gamma into rc16-17 (value 1 and up). zx_gamma: normal
; bits; zx_gam_a: A = 1 inverts the data bits; zx_gam_c: the first control
; bit is already in C (rc19 must be set).
zx_gamma:
	lda #0
zx_gam_a:
	sta __rc19
	jsr zx_bit
zx_gam_c:
	lda #1
	sta __rc16
	lda #0
	sta __rc17
zx_gl:
	bcs zx_gd
	jsr zx_bit
	lda #0
	rol a
	eor __rc19
	lsr a
	rol __rc16
	rol __rc17
	jsr zx_bit
	bra zx_gl
zx_gd:
	rts
; Next stream bit in C (most significant first).
zx_bit:
	asl __rc18
	bne zx_b1
	jsr su_get
	sec
	rol a
	sta __rc18
zx_b1:
	rts
; rc16-17 -= 1; Z set when it reaches 0.
zx_declen:
	lda __rc16
	bne zx_d1
	dec __rc17
zx_d1:
	dec __rc16
	lda __rc16
	ora __rc17
	rts
; Copy rc16-17 bytes from offset rc2-3 back in the output.
zx_copy:
	sec
	lda __rc8
	sbc __rc2
	sta __rc12
	lda __rc9
	sbc __rc3
	sta __rc13
	lda __rc10
	sbc #0
	sta __rc14
	lda #0
	sta __rc15
zx_cl:
	lda [__rc12], z
	jsr su_put
	inc __rc12
	bne zx_c1
	inc __rc13
	bne zx_c1
	inc __rc14
zx_c1:
	jsr zx_declen
	bne zx_cl
	rts
su_get:
	lda [__rc4], z
	inc __rc4
	bne su_g1
	inc __rc5
su_g1:
	rts
su_put:
	sta [__rc8], z
	inc __rc8
	bne su_p1
	inc __rc9
	bne su_p1
	inc __rc10
su_p1:
	rts

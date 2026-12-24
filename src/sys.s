; Small assembly helpers for MEGA#Markdown (llvm-mos, 45GS02).

; Capture BASIC zero page $02-$8F before llvm-mos or the editor touch it.
; save-basic.o keeps its own copy as a local symbol, so the exit path
; restores this copy before IOINIT / RESTOR / CINT.
.section .init.004,"ax",@progbits
	ldx #0
zp_boot:
	lda $02,x
	sta basic_zp,x
	inx
	cpx #$8E
	bne zp_boot

; NOLOAD/.noinit: crt0 zeros .bss after this capture, which would wipe
; the BASIC zero page before the first KERNAL call.
.section .noinit.basic_zp,"aw",@nobits
basic_zp:
	.zero 142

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

; uint8_t hyppo_mkfile(void)
; Hyppo trap $1E (mkfile): create the file named by the last setname.
; Returns 0 on success, or the Hyppo error in A on failure ($8D = exists).
.global hyppo_mkfile
.section .text.hyppo_mkfile,"ax",@progbits
hyppo_mkfile:
	lda #$1E
	sta $D640
	clv
	bcc hm_fail
	lda #0
	rts
hm_fail:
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
; llvm-mos owns $02-$7F while the editor runs. The MEGA65 KERNAL keeps
; its variables in $0002-$15FF, so a KERNAL call must see the KERNAL
; copy of $02-$7F. basic_zp holds that copy: captured at boot, then
; updated when the KERNAL returns.
.section .bss.zpswap,"aw",@nobits
mos_zp:
	.zero 126

.section .text.zp_swap,"ax",@progbits
.global zp_to_kern
zp_to_kern:
	ldy #0
ztk:
	lda $0002,y
	sta mos_zp,y
	lda basic_zp,y
	sta $0002,y
	iny
	cpy #126
	bne ztk
	rts

.global zp_to_mos
zp_to_mos:
	ldy #0
ztm:
	lda $0002,y
	sta basic_zp,y
	lda mos_zp,y
	sta $0002,y
	iny
	cpy #126
	bne ztm
	rts

.global kernal_enter
.section .text.kernal_enter,"ax",@progbits
kernal_enter:
	sei
	; BASIC 65 can rewrite the BRK vector. Point it back at the stub,
	; which lives in the loaded program below $A000.
	lda #<kern_brk
	sta $0316
	lda #>kern_brk
	sta $0317
	; Do not clear MAP here. map_clear ends with EOM, which turns IRQs
	; back on while the KERNAL is still unmapped. On BASIC 65 V920413
	; that interrupt returns to BASIC or faults the next colour-RAM fill.
	; Startup already runs with MAP clear, and kernal_leave clears MAP
	; after the KERNAL call.
	lda $01
	sta saved_01
	lda $D030
	sta saved_d030
	lda #$3F
	sta $01
	lda #$64
	sta $D030
	lda #$64
	ldx #$30
	jsr vic_write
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
	sei                ; EOM turns IRQs back on
	lda saved_01
	sta $01
	lda saved_d030
	and #$47           ; ROM8/ROMA/ROMC/ROME off; keep PAL, CRAM2K, CROM9
	sta rom_d030
	sta $D030
	; 16-bit $D030 can miss the banking register when MAP or I/O visibility
	; is wrong. The 28-bit I/O address always reaches it.
	lda rom_d030
	ldx #$30
	jsr vic_write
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
	jsr kwrap_in
	lda #0
	ldx #0
	jsr $FF6B
	jmp kwrap_out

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

; 28-bit VIC-IV access at $0FFD3000+reg. 16-bit $D0xx misses the real
; registers when MAP is set or I/O is not visible. The 32-bit [zp],Z
; load ignores MAP and $01, so startup can read VIC-IV without changing
; banking. The pointer sits at $FC-$FF. llvm-mos zero page stops at $FC,
; so compiled code cannot allocate those bytes. $FC-$FF and Z are restored
; before return. Z is 0 again, which llvm-mos and BASIC 65 both require.
; vic_read: X = register low byte ($00-$7F), value returned in A.
; vic_write: X = register low byte, A = value.
.section .bss.vic_ptr,"aw",@nobits
vic_ptr_save:
	.byte 0, 0, 0, 0
vic_a_save:
	.byte 0
vic_x_save:
	.byte 0

.section .text.vic_rw,"ax",@progbits
vic_open:
	lda $FC
	sta vic_ptr_save
	lda $FD
	sta vic_ptr_save+1
	lda $FE
	sta vic_ptr_save+2
	lda $FF
	sta vic_ptr_save+3
	lda #$00
	sta $FC
	lda #$30
	sta $FD
	lda #$FD
	sta $FE
	lda #$0F
	sta $FF
	rts
vic_close:
	lda vic_ptr_save
	sta $FC
	lda vic_ptr_save+1
	sta $FD
	lda vic_ptr_save+2
	sta $FE
	lda vic_ptr_save+3
	sta $FF
	ldz #0
	rts
vic_read:
	stx vic_x_save
	jsr vic_open
	ldx vic_x_save
	txa
	taz
	lda [$FC],z
	sta vic_a_save
	jsr vic_close
	lda vic_a_save
	ldx vic_x_save
	rts
vic_write:
	sta vic_a_save
	stx vic_x_save
	jsr vic_open
	ldx vic_x_save
	txa
	taz
	lda vic_a_save
	sta [$FC],z
	jsr vic_close
	lda vic_a_save
	ldx vic_x_save
	rts

.global map_clear
.section .text.map_clear,"ax",@progbits
map_clear:
	sei
	lda #0
	tax
	tay
	taz
	map
	eom
	; EOM re-enables interrupts even when they were disabled. The editor
	; runs with IRQs off, and after MAP is cleared the KERNAL is not at
	; $E000, so an IRQ here returns straight to BASIC on real hardware.
	sei
	rts

; void boot_save(void)
; Capture the BASIC VIC-IV state before the editor replaces it. Reads go
; through $0FFD3xxx, so startup leaves MAP, $01 and the VIC-IV knock alone.
; CHARPTR is four bytes: on real hardware the BASIC charset lives in WOM
; at $FF7E000, and CINT recomputes the pointer, so the saved bytes are
; written back after CINT.
.global boot_save
.section .text.boot_save,"ax",@progbits
boot_save:
	lda $00
	sta saved_00
	ldx #0
bs_save:
	stx vic_idx
	lda vic_regs,x
	tax
	jsr vic_read
	ldx vic_idx
	sta saved_vic,x
	inx
	cpx #NVIC
	bne bs_save
	lda #<kern_brk
	sta $0316
	lda #>kern_brk
	sta $0317
	rts

.section .rodata.vic_regs,"a",@progbits
vic_regs:
	.byte $11,$16,$18,$20,$21,$31,$4C,$4D,$54,$58,$59,$5D,$5E
	.byte $60,$61,$62,$63,$64,$65,$68,$69,$6A,$6B,$6C,$6D,$6E
NVIC = 26

.section .bss.boot_saved,"aw",@nobits
vic_save:
	.byte 0, 0, 0, 0
vic_idx:
	.byte 0
saved_00:
	.byte 0
saved_vic:
	.byte 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0

; void basic_leave(void)
; Return the machine to the BASIC 65 state saved at boot. CINT alone does
; not put VIC-IV LINESTEP, CHRCOUNT, CHARPTR, SCRNPTR or COLPTR back on
; real hardware, and a 16-bit restore can miss those registers. Clear MAP,
; map BASIC ROM, call IOINIT, RESTOR and CINT, then write the saved
; registers through the 28-bit I/O window.
.global basic_leave
.section .text.basic_leave,"ax",@progbits
basic_leave:
	sei
	cld
	; CINT on ROM 920413 uses BASIC zero page. llvm-mos has been using
	; $02-$8F, so put the boot copy back before IOINIT / RESTOR / CINT.
	ldx #0
bl_zp:
	lda basic_zp,x
	sta $02,x
	inx
	cpx #$8E
	bne bl_zp
	jsr bl_prepare
	lda #$37
	sta $01
	lda #$64
	sta $D030
	lda #$64
	ldx #$30
	jsr vic_write
	jsr $FF84
	jsr $FF8A
	jsr $FF81
	jsr map_clear
	lda #$3F
	sta $01            ; I/O visible for the restore writes
	jsr bl_restore
	; CINT can return with CHARPTR restored and $0800 still holding the
	; editor text. Clear the visible screen so BASIC READY. is readable.
	jsr bl_cls
	lda #$3F
	sta $01
	lda #$64
	sta $D030
	lda #$64
	ldx #$30
	jsr vic_write
	; BASIC's screen is not always $0800. With KERNAL mapped and the
	; restored pointers live, CHR$(147) clears the screen BASIC shows.
	lda #$93
	jsr $FFD2
	; CINT/CHROUT can leave CHARPTR off the BASIC charset. Write the
	; four bytes saved at boot back through the 28-bit I/O window.
	ldx #19
bl_chr:
	stx vic_idx
	lda saved_vic,x
	pha
	lda vic_regs,x
	tax
	pla
	jsr vic_write
	ldx vic_idx
	inx
	cpx #23
	bne bl_chr
	; BASIC's READY loop scans the keyboard from the IRQ. map_clear and
	; the restore path leave interrupts off, so a return with SEI shows a
	; blank screen and ignores keys. Leave IRQs on for BASIC.
	cli
	rts

.section .text.bl_cls,"ax",@progbits
bl_cls:
	lda #<$0800
	sta $52
	lda #>$0800
	sta $53
	ldx #8
	lda #$20
	jsr bl_fill
	lda #<$D800
	sta $52
	lda #>$D800
	sta $53
	ldx #8
	lda #$0E
	; fall through
bl_fill:
	sta cls_val
	stx cls_pages
	ldy #0
bl_f1:
	lda cls_val
	sta ($52),y
	iny
	bne bl_f1
	inc $53
	dec cls_pages
	bne bl_f1
	rts

.section .bss.bl_cls,"aw",@nobits
cls_val:
	.byte 0
cls_pages:
	.byte 0

.section .text.bl_prepare,"ax",@progbits
bl_prepare:
	; Hitext is visible only while BASIC/KERNAL ROM is unmapped.
	lda #$44
	ldx #$30
	jsr vic_write
	jsr map_clear
	lda #$47
	ldx #$2F
	jsr vic_write
	lda #$53
	ldx #$2F
	jsr vic_write
	lda #0
	ldx #$15
	jsr vic_write
	ldx #$18
	jsr vic_write
	ldx #$57
	jsr vic_write
	ldx #$1B
	jsr vic_write
	ldx #$6E
	jsr vic_read
	and #$7F
	ldx #$6E
	jsr vic_write
	ldx #$5D
	jsr vic_read
	ora #$80
	ldx #$5D
	jsr vic_write
	rts

.section .text.bl_restore,"ax",@progbits
bl_restore:
	jsr map_clear
	lda #$47
	ldx #$2F
	jsr vic_write
	lda #$53
	ldx #$2F
	jsr vic_write
	ldx #0
bs_rest:
	stx vic_idx
	lda saved_vic,x
	pha
	lda vic_regs,x
	tax
	pla
	jsr vic_write
	ldx vic_idx
	inx
	cpx #NVIC
	bne bs_rest
	ldx #$5D
	jsr vic_read
	ora #$80
	ldx #$5D
	jsr vic_write
	lda saved_00
	sta $00
	lda #0
	ldx #$15
	jsr vic_write
	lda #$FF
	sta $DC00
	sta $DC02
	rts

; void editor_vic_fix(void)
; After a KERNAL call, put the editor screen pointers back through the
; 28-bit I/O window. ROM must be unmapped so this hitext is visible.
.global editor_vic_fix
.section .text.editor_vic_fix,"ax",@progbits
editor_vic_fix:
	lda #$47
	ldx #$2F
	jsr vic_write
	lda #$53
	ldx #$2F
	jsr vic_write
	lda cols
	ldx #$58
	jsr vic_write
	lda #0
	ldx #$59
	jsr vic_write
	lda cols
	ldx #$5E
	jsr vic_write
	lda #0
	ldx #$60
	jsr vic_write
	lda #$08
	ldx #$61
	jsr vic_write
	lda #0
	ldx #$62
	jsr vic_write
	ldx #$63
	jsr vic_write
	ldx #$64
	jsr vic_write
	ldx #$65
	jsr vic_write
	lda #$00
	ldx #$68
	jsr vic_write
	lda #$F0
	ldx #$69
	jsr vic_write
	lda #$05
	ldx #$6A
	jsr vic_write
	lda #0
	ldx #$6B
	jsr vic_write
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

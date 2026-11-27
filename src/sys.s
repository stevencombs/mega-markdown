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
; llvm-mos exit code puts back) before any KERNAL call; kernal_leave puts
; our mapping back. Interrupts stay off; the KERNAL may enable them itself.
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
	lda saved_d030
	sta $D030
	lda saved_01
	sta $01
	rts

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

; void system_reset(void)
; Put back the ROM mapping BASIC had (the llvm-mos start-up code hides the
; ROM at $A000-$CFFF and the KERNAL reset code needs it), then reset through
; the reset vector at $FFFC.
.global system_reset
.section .text.system_reset,"ax",@progbits
system_reset:
	sei
	cld
	lda #$3F
	sta $01
	lda #$64
	sta $D030
	jmp ($FFFC)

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

; void store_unpack(uint16_t len)   (v1.01)
; Unpack the compressed store (tools/packstore.py: "MMZ" at __hi_end (v1.03;
; $B800 before), then the LZ stream) from bank-0 RAM at __hi_end + 3 into bank 1 at $12000 (STORE_BANK),
; len bytes. 32-bit [zp],z pointers read the RAM under I/O and the KERNAL
; as DLOAD filled it. Stream: c < $80: c+1 literal bytes; c >= $80: copy
; (c & $7F) + 4 bytes from a 16-bit offset back in the output.
; rc4-7 source, rc8-11 destination, rc12-15 back reference, rc16-17 end
; (low 16 bits of the destination; the bank byte stays 1), rc18 count.
.global store_unpack
.section .text.store_unpack,"ax",@progbits
store_unpack:
	sta __rc16
	txa
	clc
	adc #$20
	sta __rc17
	lda #mos16lo(__hi_end+3)   ; v1.03: the store follows the hi code
	sta __rc4
	lda #mos16hi(__hi_end+3)
	sta __rc5
	lda #0
	sta __rc6
	sta __rc7
	sta __rc8
	sta __rc11
	sta __rc15
	lda #$20
	sta __rc9
	lda #$01
	sta __rc10
	ldz #0
su_loop:
	lda __rc9
	cmp __rc17
	bcc su_go
	bne su_done
	lda __rc8
	cmp __rc16
	bcs su_done
su_go:
	jsr su_get
	tax
	bmi su_match
	inx
	stx __rc18
su_lit:
	jsr su_get
	jsr su_put
	dec __rc18
	bne su_lit
	bra su_loop
su_match:
	and #$7F
	clc
	adc #4
	sta __rc18
	jsr su_get
	sta __rc12
	jsr su_get
	sta __rc13
	sec
	lda __rc8
	sbc __rc12
	sta __rc12
	lda __rc9
	sbc __rc13
	sta __rc13
	lda __rc10
	sbc #0
	sta __rc14
su_copy:
	lda [__rc12], z
	jsr su_put
	inc __rc12
	bne su_c1
	inc __rc13
	bne su_c1
	inc __rc14
su_c1:
	dec __rc18
	bne su_copy
	bra su_loop
su_done:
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

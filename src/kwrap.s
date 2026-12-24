; KERNAL calls must run with the KERNAL zero page in $02-$7F.
; llvm-mos keeps its imaginary registers there, so each wrapper swaps
; the two copies around the ROM call. This code is copied to $0400 at
; startup because the resident region at $2001 is full.

.section .kwrap,"ax",@progbits

.global kwrap_in
kwrap_in:
	sta kwrap_a
	stx kwrap_x
	sty kwrap_y
	jsr zp_to_kern
	lda kwrap_a
	ldx kwrap_x
	ldy kwrap_y
	rts

.global kwrap_out
kwrap_out:
	sta kwrap_a
	php
	jsr zp_to_mos
	plp
	lda kwrap_a
	rts

; BASIC 65 V920413 BRK vector $0316 points at $CE26. That address is the
; KERNAL handler only while ROM is mapped. A CBDOS call can clear the ROM
; bits, and $CE26 then holds overlay RAM. Map the KERNAL back in, then
; enter the real handler. The BRK stack frame is left untouched.
.section .kbrk,"ax",@progbits
.global kern_brk
kern_brk:
	pha
	lda #$3F
	sta $01
	lda #$64
	sta $D030
	pla
	jmp $CE26

.section .kwrap,"ax",@progbits
.global cbm_k_chrin
cbm_k_chrin:
	jsr kwrap_in
	jsr $FFCF
	jmp kwrap_out

.global cbm_k_chrout
cbm_k_chrout:
	jsr kwrap_in
	jsr $FFD2
	jmp kwrap_out

.global cbm_k_readst
cbm_k_readst:
	jsr kwrap_in
	jsr $FFB7
	jmp kwrap_out

.global cbm_k_clrch
cbm_k_clrch:
	jsr kwrap_in
	jsr $FFCC
	jmp kwrap_out

.global cbm_k_close
cbm_k_close:
	jsr kwrap_in
	jsr $FFC3
	jmp kwrap_out

.global cbm_k_open
cbm_k_open:
	jsr kwrap_in
	jsr $FFC0
	bcs kopen_err
	lda #0
kopen_err:
	jmp kwrap_out

.global cbm_k_chkin
cbm_k_chkin:
	jsr kwrap_in
	tax
	jsr $FFC6
	bcs kchin_err
	lda #0
kchin_err:
	jmp kwrap_out

.global cbm_k_chkout
cbm_k_chkout:
	jsr kwrap_in
	tax
	jsr $FFC9
	bcs kchout_err
	lda #0
kchout_err:
	jmp kwrap_out

.global cbm_k_setlfs
cbm_k_setlfs:
	sta kwrap_a
	stx kwrap_x
	lda $04
	sta kwrap_y
	jsr zp_to_kern
	lda kwrap_a
	ldx kwrap_x
	ldy kwrap_y
	sty setlfs_sa
	jsr $FFBA
	jmp kwrap_out

.global cbm_k_setnam
cbm_k_setnam:
	; strlen and the pointer live in llvm-mos zero page, so measure the
	; name before swapping in the KERNAL copy.
	lda $04
	pha
	lda $05
	pha
	jsr strlen
	sta kwrap_a
	pla
	sta kwrap_y
	pla
	sta kwrap_x
	jsr zp_to_kern
	lda kwrap_a
	ldx kwrap_x
	ldy kwrap_y
	jsr $FFBD
	jmp kwrap_out

.section .bss.kwrap,"aw",@nobits
kwrap_a:
	.byte 0
kwrap_x:
	.byte 0
kwrap_y:
	.byte 0
.global setlfs_sa
setlfs_sa:
	.byte 0

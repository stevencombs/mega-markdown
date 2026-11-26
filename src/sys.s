; Small assembly helpers for MEGA#Markdown (llvm-mos, 45GS02).

; uint8_t hyppo_writefile(void)
; Hyppo DOS trap $1C (writefile): writes the 512-byte SD sector buffer
; ($FFD6E00) to the current sector of the currently open file, then
; advances. Returns 1 when the carry flag says success, 0 otherwise
; (including end of the existing file length).
.global hyppo_writefile
.section .text.hyppo_writefile,"ax",@progbits
hyppo_writefile:
	lda #$1C
	sta $D640
	clv
	bcs hw_ok
	lda #0
	rts
hw_ok:
	lda #1
	rts

; void kernal_setbnk00(void)
; KERNAL SETBNK ($FF6B): data and filename both in bank 0.
.global kernal_setbnk00
.section .text.kernal_setbnk00,"ax",@progbits
kernal_setbnk00:
	lda #0
	ldx #0
	jsr $FF6B
	rts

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

; void system_reset(void): jump through the reset vector.
.global system_reset
.section .text.system_reset,"ax",@progbits
system_reset:
	jmp ($FFFC)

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

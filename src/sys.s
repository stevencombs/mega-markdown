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

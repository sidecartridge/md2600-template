; From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
; target/atari2600/src/handover.inc at commit e8574f6, unchanged.
; ---------------------------------------------------------------------------
; The hand-over: how a ROM gives the running console to another image of the
; board with no power cycle. The cartridge port has no reset line: once the
; 6507 runs, only its program decides what it reads next. So the program
; leaves the cartridge before the board changes images:
;  1. The board writes HANDOVER_GO_VALUE at HANDOVER_GO, in the ROM it
;     serves.
;  2. The program reads the go word once a frame (HANDOVER_CHECK) and, on
;     that value, silences and blanks the TIA, copies the routine's
;     HANDOVER_BYTES bytes to its RAM at HANDOVER_RAM (HANDOVER_PREPARE) and
;     jumps there (HANDOVER_LEAVE).
;  3. The routine reads HANDOVER_TRIGGER once: the one cartridge address it
;     touches before it comes back. The board, which watches for that read,
;     changes images. The routine counts in RAM, where every address has
;     A12 low, then jumps through the reset vector, read 329,221 cycles
;     after the trigger (276 ms on NTSC, 278 on PAL): the ROM the board
;     serves by then answers it, as at a power-on.
; The board's side: rp/src/include/handover.h; tools/dev/handover_check.py
; checks the two agree, and src/handrom.asm runs it on the emulator. The
; page: docs/handover.md.
;
; The routine is the springboard of Booster's bring-up firmware, byte for
; byte (rp2350-booster-bootloader, bringup/src/include/springboard_rom.h at
; commit 17b6882), which handed a PAL console over and back 61 times in a
; row. It ran from $80 there; its branches are relative, so it runs from
; HANDOVER_RAM as it is.
;
; A ROM that hands over:
;  - keeps HANDOVER_GO free in the bank its program checks from (the mark
;    page, $FE00-$FEFF, holds no code in this repository's ROMs);
;  - checks in VBLANK, after everything the frame sends to the board, and
;    keeps its stack and its own RAM off HANDOVER_RAM's 16 bytes;
;  - has no hotspot or port at HANDOVER_TRIGGER: plain ROMs and F8, F6, F4,
;    EF, DF, BF, FA and their Superchip forms, not JANE, F0 or E0;
;  - holds the routine where reading it meets no page the board captures,
;    and in one page (HANDOVER_ROUTINE checks that: an index across a page
;    makes a read the program does not see).
; ---------------------------------------------------------------------------

HANDOVER_GO        = $FEF4      ; the go word: a byte of the ROM, the board's
HANDOVER_GO_VALUE  = $A5        ; "go"; any other value is "stay"
HANDOVER_TRIGGER   = $1FF0      ; the routine's read: A0-A11 $FF0, A12 high
HANDOVER_VECTOR    = $1FFC      ; the reset vector, addressed the same way
HANDOVER_RAM       = $E0        ; where the routine runs: $E0-$EF
HANDOVER_BYTES     = 16

; Once a frame, in VBLANK: to HandoverGo when the go word says so; 9 cycles
; when it does not. One read of HANDOVER_GO, no index.
        MAC HANDOVER_CHECK
        lda HANDOVER_GO
        cmp #HANDOVER_GO_VALUE
        bne .handoverStay
        jmp HandoverGo
.handoverStay
        ENDM

; At HandoverGo: no sound and no picture while the 6507 is away (the TIA
; keeps drawing every line from its registers, and keeps the last tone),
; then the routine into RAM.
        MAC HANDOVER_PREPARE
        lda #0
        sta AUDV0
        sta AUDV1
        lda #2
        sta VBLANK
        ldx #HANDOVER_BYTES-1
.handoverCopy
        lda HandoverRoutine,x
        sta HANDOVER_RAM,x
        dex
        bpl .handoverCopy
        ENDM

; The program's last instruction.
        MAC HANDOVER_LEAVE
        jmp HANDOVER_RAM
        ENDM

; The routine's bytes, once in the ROM. As it runs from HANDOVER_RAM:
;   $E0  lda HANDOVER_TRIGGER   ; the trigger: the board changes images now
;   $E3  ldy #0
;   $E5  ldx #0                 ; 256 x (2 + 1,279 + 5) - 1 cycles
;   $E7  dex
;   $E8  bne $E7
;   $EA  dey
;   $EB  bne $E5
;   $ED  jmp (HANDOVER_VECTOR)  ; the reset vector, from the new ROM
        MAC HANDOVER_ROUTINE
HandoverRoutine
        .byte $AD, <HANDOVER_TRIGGER, >HANDOVER_TRIGGER
        .byte $A0, $00
        .byte $A2, $00
        .byte $CA
        .byte $D0, $FD
        .byte $88
        .byte $D0, $F8
        .byte $6C, <HANDOVER_VECTOR, >HANDOVER_VECTOR
        IF . - HandoverRoutine != HANDOVER_BYTES
          ECHO "the hand-over routine is not", HANDOVER_BYTES, "bytes"
          ERR
        ENDIF
        IF >HandoverRoutine != >(. - 1)
          ECHO "the hand-over routine crosses a page at", HandoverRoutine
          ERR
        ENDIF
        ENDM

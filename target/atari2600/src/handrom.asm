; From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
; target/atari2600/src/handrom.asm at commit e8574f6, unchanged.
; ---------------------------------------------------------------------------
; Hand-over test ROM for the SidecarTridge VCS ROM emulator (4 KB): a plain
; frame with a coloured screen that runs the hand-over (src/handover.inc).
; From frame GO_FRAMES on it reads the go word once a frame, in VBLANK, and
; on "go" silences and blanks the TIA, copies the routine to RAM and leaves
; the cartridge: one read of the trigger, 329,221 cycles later the reset
; vector, all between in RAM. Whatever ROM is served then answers it: on the
; emulator this one, so it starts again.
;
; No board is needed: the go word is in the image. The check
; (tools/dev/handover_check.py) reads the 6507's cartridge accesses.
;
; The frame mark ($FE10, $FE20, $FE30) once a frame and the frame counter at
; $82-$83, as the test ROM. The window and channel pages $F800-$FDFF hold no
; code or data; nothing is at the trigger's address ($FFF0): the reset code
; is at $F000.
;
; Build options (dasm -D...): TV_NTSC=1 for an NTSC frame (PAL otherwise).
; GO: the go word in the image: 0 "stay" (the ROM a board would serve), 1
; "go", 2 a value that is not "go" (the ROM must stay). Builds that must
; fail the check, with GO=1: BREAK_READ=1, the routine reads a cartridge
; address while it is away; BREAK_WAIT=1, it comes back after one pass of its
; outer loop; BREAK_VECTOR=1, it comes back through another vector.
; ---------------------------------------------------------------------------

        processor 6502
        include "vcs.h"
        include "macro.h"
        include "handover.inc"

        IFNCONST TV_NTSC
TV_NTSC = 0
        ENDIF
        IFNCONST GO
GO = 0
        ENDIF
        IFNCONST BREAK_READ
BREAK_READ = 0
        ENDIF
        IFNCONST BREAK_WAIT
BREAK_WAIT = 0
        ENDIF
        IFNCONST BREAK_VECTOR
BREAK_VECTOR = 0
        ENDIF

; --- TV standard (as src/inputrom.asm) -------------------------------------------
        IF TV_NTSC
VBLANK_TIM      = 43            ; 37 lines with the WSYNC after it
VISIBLE_LINES   = 192
OVERSCAN_TIM    = 35            ; 30 lines: 262 in all
COL_SCREEN      = $C6           ; green
        ELSE
VBLANK_TIM      = 52            ; 45 lines
VISIBLE_LINES   = 228
OVERSCAN_TIM    = 42            ; 36 lines: 312 in all
COL_SCREEN      = $56           ; the same on PAL's palette
        ENDIF

GO_FRAMES       = 60            ; the go word is read from this frame on
NOT_GO          = $5A           ; GO=2: neither "stay"'s 0 nor "go"
MARK_FRAME_1    = $FE10
MARK_FRAME_2    = $FE20
MARK_FRAME_3    = $FE30
CAPTURE_PAGES   = $F800         ; the windows and the channel: $F800-$FDFF
OTHER_VECTOR    = $1FF8         ; BREAK_VECTOR: where the routine jumps through

; --- RIOT RAM --------------------------------------------------------------------
        seg.u vars
        org $80
        ds 2                    ; $80-$81: as the test ROM, unused here
FRAMES          ds 2            ; $82-$83: frames since the last reset
        IF . > HANDOVER_RAM
          ECHO "the variables run into the hand-over's RAM at", .
          ERR
        ENDIF

; --- The ROM ----------------------------------------------------------------------
        seg code
        org $F000

Reset
        CLEAN_START

MainLoop
; --- VSYNC: 3 lines --------------------------------------------------------------
        lda #2
        sta VBLANK
        sta VSYNC
        sta WSYNC
        sta WSYNC
        sta WSYNC
        lda #0
        sta VSYNC

; --- VBLANK: the frame mark, the counter, then the go word ------------------------
        bit MARK_FRAME_1
        bit MARK_FRAME_2
        bit MARK_FRAME_3
        lda #VBLANK_TIM
        sta TIM64T
        inc FRAMES
        bne .counted
        inc FRAMES+1
.counted
        lda FRAMES+1
        bne .check
        lda FRAMES
        cmp #GO_FRAMES
        bcc .nocheck
.check
        HANDOVER_CHECK
.nocheck
.vwait  bit TIMINT
        bpl .vwait
        sta WSYNC
        lda #0
        sta VBLANK

; --- Visible lines: one colour ----------------------------------------------------
        lda #COL_SCREEN
        sta COLUBK
        ldx #VISIBLE_LINES
.line   sta WSYNC
        dex
        bne .line

; --- Overscan ----------------------------------------------------------------------
        lda #2
        sta VBLANK
        lda #OVERSCAN_TIM
        sta TIM64T
.owait  bit TIMINT
        bpl .owait
        sta WSYNC
        jmp MainLoop

; --- The hand-over -----------------------------------------------------------------
HandoverGo
        HANDOVER_PREPARE
        IF BREAK_READ
        ; `dex`, `bne` become `lda $1000`: a cartridge read on every pass.
        lda #$AD
        sta HANDOVER_RAM+7
        lda #$00
        sta HANDOVER_RAM+8
        lda #$10
        sta HANDOVER_RAM+9
        ENDIF
        IF BREAK_WAIT
        lda #1                  ; `ldy #1`: one pass of the outer loop
        sta HANDOVER_RAM+4
        ENDIF
        IF BREAK_VECTOR
        lda #<OTHER_VECTOR      ; `jmp (OTHER_VECTOR)`
        sta HANDOVER_RAM+14
        ENDIF
        HANDOVER_LEAVE

        HANDOVER_ROUTINE

        IF . > CAPTURE_PAGES
          ECHO "the code runs into the window pages at", .
          ERR
        ENDIF

        org $FE00               ; the mark page: the marks and the go word
        .byte 0
        org HANDOVER_GO
        IF GO == 1
        .byte HANDOVER_GO_VALUE
        ENDIF
        IF GO == 2
        .byte NOT_GO
        ENDIF
        IF GO == 0
        .byte 0
        ENDIF

        org $FFF8               ; BREAK_VECTOR's vector: the ROM still restarts
        .word Reset
        org $FFFC
        .word Reset             ; RESET
        .word Reset             ; IRQ/BRK

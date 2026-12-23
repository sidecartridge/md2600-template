; ---------------------------------------------------------------------------
; The input windows' demo (4 KB): the 6507 tells the board what the player
; does, and the board draws it.
;
; Once a frame, in VBLANK, it reads the joysticks, the fire buttons and the
; console's switches, and sends each with one read of its window
; (windows.inc): a read of WINDOW_SWCHA + v tells the board v. FRAME goes
; last: the board then takes the frame's values together.
;
; It keeps none of them. The kernel draws 15 bands in the colours the board
; writes at BOARD_COLOURS (rp/src/inputdemo.c), so a band that lights went
; from the player to the board and back to the TV. From the top, player 0:
; right, left, down, up, fire; player 1: the same; the switches: RESET,
; SELECT, black and white, left and right difficulty B. With no board every
; band stays grey.
;
; The one rule: a read of a window is a value sent, whoever makes it. Send
; with `cmp WINDOW,x` only: the index never leaves the page. An index that
; crosses a page makes the 6507 read a wrong address first, in another
; window.
;
; It hands the console over (handover.inc) and reads the frame mark, as every
; ROM the app serves. The page: docs/input-windows.md. After
; vcs-rom-emulator's target/atari2600/src/inputrom.asm at commit 3ad0d6d, its
; test of the same.
;
; Build options (dasm -D...): TV_NTSC=1 for an NTSC frame (PAL otherwise);
; BREAK_CROSS=1 sends the joysticks through an index that crosses a page: the
; build input_check.py must refuse.
; ---------------------------------------------------------------------------

        processor 6502
        include "vcs.h"
        include "macro.h"
        include "handover.inc"
        include "windows.inc"

        IFNCONST TV_NTSC
TV_NTSC = 0
        ENDIF
        IFNCONST BREAK_CROSS
BREAK_CROSS = 0
        ENDIF

        IF TV_NTSC
VBLANK_TIM      = 43            ; 37 lines with the WSYNC after it
TOP_LINES       = 12            ; 192 visible lines in all
BAND_LINES      = 10
BOTTOM_LINES    = 18
OVERSCAN_TIM    = 35            ; 30 lines: 262 in all
        ELSE
VBLANK_TIM      = 52            ; 45 lines
TOP_LINES       = 24            ; 228 visible lines in all
BAND_LINES      = 12
BOTTOM_LINES    = 12
OVERSCAN_TIM    = 42            ; 36 lines: 312 in all
        ENDIF
BLACK_LINES     = 2             ; a band's last lines, so two lit ones side
                                ; by side stay apart
GAP_LINES       = 6             ; between the groups
BANDS           = 15            ; 5 a group

COL_OFF         = $02           ; a band not lit

MARK_FRAME_1    = $FE10         ; the frame mark (markpage.h)
MARK_FRAME_2    = $FE20
MARK_FRAME_3    = $FE30

; --- RIOT RAM --------------------------------------------------------------------
        seg.u vars
        org $80
        ds 2                    ; $80-$81: as the other ROMs, unused here
FRAMES          ds 2            ; $82-$83: frames since the last reset
TMP             ds 1

; Draw A for X lines, from this one: at 21 cycles from its WSYNC at most,
; before the picture.
        MAC LINES
        sta COLUBK
.line   sta WSYNC
        dex
        bne .line
        ENDM

; --- The ROM ----------------------------------------------------------------------
        seg code
        org $F000

Reset
        CLEAN_START             ; all RAM 0
        lda #0
        sta SWACNT              ; the joysticks' port reads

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

; --- VBLANK: the frame mark, the counter -------------------------------------------
        bit MARK_FRAME_1
        bit MARK_FRAME_2
        bit MARK_FRAME_3
        lda #VBLANK_TIM
        sta TIM64T
        inc FRAMES
        bne .counted
        inc FRAMES+1
.counted

; --- The inputs, one read each: 0 is pressed ----------------------------------------
        ldx SWCHA               ; the joysticks: player 0 in bits 7-4, 1 in 3-0
        IF BREAK_CROSS
        inx                     ; $FAFF + X: the 6507 reads WINDOW_FIRE first
        cmp WINDOW_SWCHA-1,x
        ELSE
        cmp WINDOW_SWCHA,x
        ENDIF
        lda INPT5               ; the fire buttons: player 1's to bit 6
        and #$80
        lsr
        sta TMP
        lda INPT4               ; player 0's in bit 7
        and #$80
        ora TMP
        tax
        cmp WINDOW_FIRE,x
        ldx SWCHB               ; the console's switches
        cmp WINDOW_SWCHB,x
        ldx FRAMES              ; last: the frame's set is complete
        cmp WINDOW_FRAME,x

; --- The go word, after the frame's sends --------------------------------------------
        HANDOVER_CHECK
.vwait  bit TIMINT
        bpl .vwait
        sta WSYNC
        lda #0
        sta VBLANK

; --- Visible lines: the board's colours, a band each --------------------------------
        ldx #TOP_LINES
        LINES
        ldy #0
.band   lda BOARD_COLOURS,y
        ldx #BAND_LINES-BLACK_LINES
        LINES
        lda #0
        ldx #BLACK_LINES
        cpy #4                  ; after each player's bands, a gap
        beq .gap
        cpy #9
        bne .black
.gap    ldx #BLACK_LINES+GAP_LINES
.black  LINES
        iny
        cpy #BANDS
        bne .band
        ldx #BOTTOM_LINES
        LINES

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
        HANDOVER_LEAVE

        align 16                ; the routine's 16 bytes in one page
        HANDOVER_ROUTINE

        IF . > $F700
          ECHO "the code runs into the board's colours at", .
          ERR
        ENDIF

        org $F700               ; the board's: a colour a band
BOARD_COLOURS
        ds BANDS, COL_OFF

        org WINDOW_FRAME        ; the input windows, then the channel's pages:
        ds $600, 0              ; no code and no data
        org $FE00               ; the mark page: the marks and the go word
        .byte 0
        org HANDOVER_GO
        .byte 0                 ; "stay"

        org $FFFC
        .word Reset             ; RESET
        .word Reset             ; IRQ/BRK

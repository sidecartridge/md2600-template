; ---------------------------------------------------------------------------
; The playfield framebuffer (4 KB): the screen is a picture the board draws,
; 40 cells across, 113 rows on PAL and 95 on NTSC, a colour a row.
;
; The kernel writes the playfield's colour and its six registers on every
; line, PF0, PF1 and PF2 for the left half and again, mid-line, for the right
; half, from seven arrays in the ROM, a byte a row. The board puts the next
; picture in them right after the frame mark, while the 6507 is in VBLANK and
; reads none (rp/src/fb.c). Here they are empty: black until then.
;
; A row is two lines. A load from an array that starts its page is always 4
; cycles, so each store ends at the same cycle after its WSYNC, and each has a
; window: for the right half, once the left half is drawn and before the
; right one is:
;   COLUPF   7   before 22, where the playfield starts
;   PF0     14   left, before 22        PF0     35   right, 28-49
;   PF1     21   left, before 28        PF1     42   right, 39-54
;   PF2     28   left, before 38        PF2     51   right, 50-65
;
; Any picture: a game's too, with the three bytes of its sound. It sends the inputs through their windows
; (windows.inc), hands the console over (handover.inc) and reads the frame
; mark, as every ROM the app serves. The page: docs/framebuffer.md. After
; vcs-rom-emulator's target/atari2600/src/fbrom.asm at commit 644535f, whose
; kernel this is.
;
; Build options (dasm -D...): TV_NTSC=1 for an NTSC frame (PAL otherwise);
; TEST_FRAME=1 with fbtool.py's picture in the arrays, for fb_check.py;
; BREAK_TIMING=1 writes the right half's PF1 14 cycles late, after its window:
; the build fb_check.py must refuse.
; ---------------------------------------------------------------------------

        processor 6502
        include "vcs.h"
        include "macro.h"
        include "handover.inc"
        include "windows.inc"

        IFNCONST TV_NTSC
TV_NTSC = 0
        ENDIF
        IFNCONST TEST_FRAME
TEST_FRAME = 0
        ENDIF
        IFNCONST BREAK_TIMING
BREAK_TIMING = 0
        ENDIF
        IF TEST_FRAME
        include "fbframe.inc"
        ENDIF

        IF TV_NTSC
VBLANK_TIM      = 43            ; 37 lines with the WSYNC after it
VISIBLE_LINES   = 192
OVERSCAN_TIM    = 35            ; 30 lines: 262 in all
        ELSE
VBLANK_TIM      = 52            ; 45 lines
VISIBLE_LINES   = 228
OVERSCAN_TIM    = 42            ; 36 lines: 312 in all
        ENDIF

; The visible lines: two black ones, then the rows down to the last. fbtool.py
; writes the board's header from these names and the arrays' (fb_layout.h).
FB_LINES_PER_ROW = 2
FB_ROWS         = (VISIBLE_LINES - 2) / FB_LINES_PER_ROW

MARK_FRAME_1    = $FE10         ; the frame mark (markpage.h)
MARK_FRAME_2    = $FE20
MARK_FRAME_3    = $FE30
MARK_SOUND_AUDC = $FEF0         ; the picture's sound, the board's: channel 0's
MARK_SOUND_AUDF = $FEF1
MARK_SOUND_AUDV = $FEF2

; --- RIOT RAM --------------------------------------------------------------------
        seg.u vars
        org $80
        ds 2                    ; $80-$81: as the other ROMs, unused here
FRAMES          ds 2            ; $82-$83: frames since the last reset
TMP             ds 1

; One of a row's lines, but its last instruction: 51 cycles from the WSYNC.
        MAC ROW_LINE
        sta WSYNC
        lda FB_COLPF,y
        sta COLUPF              ; 7
        lda FB_PF0L,y
        sta PF0                 ; 14
        lda FB_PF1L,y
        sta PF1                 ; 21
        lda FB_PF2L,y
        sta PF2                 ; 28
        lda FB_PF0R,y
        sta PF0                 ; 35
        IF BREAK_TIMING
        ds 7, $EA               ; NOPs
        ENDIF
        lda FB_PF1R,y
        sta PF1                 ; 42
        nop                     ; 44
        lda FB_PF2R,y
        sta PF2                 ; 51
        ENDM

; --- The ROM ----------------------------------------------------------------------
        seg code
        org $F000

Reset
        CLEAN_START             ; all RAM 0; the playfield repeated, not
                                ; reflected; the background black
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

; --- VBLANK: the frame mark, and the board puts the picture in; the counter ---------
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
        cmp WINDOW_SWCHA,x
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

; --- Visible lines ------------------------------------------------------------------
        tay                     ; row 0
        lda MARK_SOUND_AUDC     ; in by now, with the picture
        sta AUDC0
        lda MARK_SOUND_AUDF
        sta AUDF0
        lda MARK_SOUND_AUDV
        sta AUDV0
        sta WSYNC               ; a black line, and another to the row's WSYNC
.row    ROW_LINE
        ROW_LINE
        iny                     ; 53
        cpy #FB_ROWS            ; 55
        bne .row                ; 58
        sta WSYNC               ; overscan begins: no playfield is left for the
        lda #0                  ; next frame's black lines
        sta PF0
        sta PF1
        sta PF2

; --- Overscan ----------------------------------------------------------------------
        lda #2
        sta VBLANK
        lda #OVERSCAN_TIM
        sta TIM64T
.owait  bit TIMINT
        bpl .owait
        sta WSYNC
        jmp MainLoop

        IF . > $F100
          ECHO "the code runs into the picture at", .
          ERR
        ENDIF

; --- The picture: seven arrays, a page each ------------------------------------------
        MAC FB_ARRAY            ; its page, its name
        org {1}
{2}
        IF TEST_FRAME
        {2}_DATA
        ENDIF
        ds {1} + $100 - ., 0
        ENDM

        FB_ARRAY $F100, FB_COLPF
        FB_ARRAY $F200, FB_PF0L
        FB_ARRAY $F300, FB_PF1L
        FB_ARRAY $F400, FB_PF2L
        FB_ARRAY $F500, FB_PF0R
        FB_ARRAY $F600, FB_PF1R
        FB_ARRAY $F700, FB_PF2R

        org WINDOW_FRAME        ; the input windows, then the channel's pages:
        ds $600, 0              ; no code and no data
        org $FE00               ; the mark page: the marks and the go word
        .byte 0
        org MARK_SOUND_AUDC     ; silence, until the first picture
        .byte 0, 0, 0
        org HANDOVER_GO
        .byte 0                 ; "stay"

; --- The hand-over -----------------------------------------------------------------
        org $FF00
        HANDOVER_ROUTINE        ; its 16 bytes in one page
HandoverGo
        HANDOVER_PREPARE
        HANDOVER_LEAVE

        org $FFFC
        .word Reset             ; RESET
        .word Reset             ; IRQ/BRK

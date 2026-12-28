; ---------------------------------------------------------------------------
; The playfield framebuffer with samples (4 KB): fbrom.asm's picture and its
; inputs, and on every line of the frame a value of the volume, which makes a
; recorded sound of it: 312 a frame on PAL, 262 on NTSC, some 15,700 a second.
;
; With AUDC0 at 0, channel 0 puts out AUDV0 itself, 16 levels. A value a line
; is a sound only when all of them are the same time apart, so EVERY line ends
; its store at the same cycle, 58 after its WSYNC: the lines of the picture,
; where that is the first free one, and also those of VSYNC, VBLANK and
; overscan, with whatever else they do. No line is waited for with a timer:
; each is written here, and counted. No line may cross a page with a branch: it
; would take a cycle more.
;
; The samples are in the half of the arrays' pages that the picture leaves:
;   SAMPLES_A, SAMPLES_B   a row's first line and its second, a byte a row
;   SAMPLES_BLANK          overscan's lines, then VSYNC's
;   SAMPLES_VBLANK         VBLANK's, then the two black ones: twice, SAMPLES_SET
;                          apart, as the board writes while they play
; The board writes the next frame of them right after the frame mark, and at
; MARK_SAMPLES which of the two SAMPLES_VBLANK is next (rp/src/sample.c). With
; no new ones the last frame plays again.
;
; Channel 1 has the picture's sound (fb.h). The page: docs/samples.md. The
; picture's kernel is fbrom.asm's; the samples are after vcs-rom-emulator's
; target/atari2600/src/soundrom.asm at commit 40a5401, which has no picture.
;
; Build options (dasm -D...): TV_NTSC=1 for an NTSC frame (PAL otherwise);
; TEST_FRAME=1 with fbtool.py's picture in the arrays and samples that change
; on every line; BREAK_SKIP=1 leaves out the store of the hand-over's line, and
; BREAK_CYCLE=1 makes it 2 cycles late: the builds sample_check.py must refuse.
; ---------------------------------------------------------------------------

        processor 6502
        include "vcs.h"
NO_ILLEGAL_OPCODES = 1          ; SLEEP's
        include "macro.h"
        include "handover.inc"
        include "windows.inc"

        IFNCONST TV_NTSC
TV_NTSC = 0
        ENDIF
        IFNCONST TEST_FRAME
TEST_FRAME = 0
        ENDIF
        IFNCONST BREAK_SKIP
BREAK_SKIP = 0
        ENDIF
        IFNCONST BREAK_CYCLE
BREAK_CYCLE = 0
        ENDIF
        IF TEST_FRAME
        include "fbframe.inc"
        ENDIF

VSYNC_LINES     = 3
        IF TV_NTSC
VBLANK_LINES    = 37
VISIBLE_LINES   = 192
OVERSCAN_LINES  = 30            ; 262 in all
        ELSE
VBLANK_LINES    = 45
VISIBLE_LINES   = 228
OVERSCAN_LINES  = 36            ; 312 in all
        ENDIF

; The visible lines: two black ones, then the rows down to the last. The
; board's headers are written from these names and the arrays' (fb_layout.h,
; sample_layout.h).
FB_LINES_PER_ROW = 2
FB_ROWS         = (VISIBLE_LINES - 2) / FB_LINES_PER_ROW
SAMPLES_SET     = 64
SAMPLES_IN_BLANK = OVERSCAN_LINES + VSYNC_LINES
SAMPLES_IN_VBLANK = VBLANK_LINES + 2

MARK_FRAME_1    = $FE10         ; the frame mark (markpage.h)
MARK_FRAME_2    = $FE20
MARK_FRAME_3    = $FE30
MARK_SOUND_AUDC = $FEF0         ; the picture's sound, the board's: channel 1's
MARK_SOUND_AUDF = $FEF1
MARK_SOUND_AUDV = $FEF2
MARK_SAMPLES    = $FEF5         ; the next SAMPLES_VBLANK: 0 or SAMPLES_SET

; --- RIOT RAM --------------------------------------------------------------------
        seg.u vars
        org $80
        ds 2                    ; $80-$81: as the other ROMs, unused here
FRAMES          ds 2            ; $82-$83: frames since the last reset
TMP             ds 1
SET             ds 1            ; the frame's SAMPLES_VBLANK

; The end of every line, from cycle 51 to 58: the sample Y of a page.
        MAC SAMPLE
        lda {1},y
        sta AUDV0
        ENDM

; So many lines that do nothing else, after a line that ended by cycle 64.
        MAC SAMPLE_LINES        ; how many, their page
        ldx #{1}
.line   sta WSYNC
        jsr Delay48
        SLEEP 3                 ; 51
        SAMPLE {2}              ; 58
        iny
        dex
        bne .line               ; 65; 64 after the last
        ENDM

; One of a row's lines: fbrom.asm's 51 cycles, then its sample.
        MAC ROW_LINE            ; its samples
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
        lda FB_PF1R,y
        sta PF1                 ; 42
        nop                     ; 44
        lda FB_PF2R,y
        sta PF2                 ; 51
        SAMPLE {1}              ; 58
        ENDM

; --- The ROM ----------------------------------------------------------------------
        seg code
        org $F000

Reset
        CLEAN_START             ; all RAM 0; the playfield repeated, not
                                ; reflected; the background black; AUDC0 0
        lda #0
        sta SWACNT              ; the joysticks' port reads

MainLoop
; --- Overscan ----------------------------------------------------------------------
        sta WSYNC               ; no playfield is left for the next frame's
        lda #0                  ; black lines
        sta PF0
        sta PF1
        sta PF2                 ; 11
        tay                     ; SAMPLES_BLANK's first
        lda #2
        sta VBLANK              ; 18
        lda MARK_SAMPLES        ; the board wrote it at this frame's mark
        sta SET                 ; 25
        jsr Delay24
        nop                     ; 51
        SAMPLE SAMPLES_BLANK
        iny
        SAMPLE_LINES OVERSCAN_LINES - 1, SAMPLES_BLANK

; --- VSYNC: 3 lines --------------------------------------------------------------
        lda #2
        sta WSYNC
        sta VSYNC               ; 3
        jsr Delay48             ; 51
        SAMPLE SAMPLES_BLANK
        iny
        SAMPLE_LINES VSYNC_LINES - 1, SAMPLES_BLANK

        jmp VerticalBlank       ; 67: VBLANK's lines are in the last page

Visible
; --- Visible lines: two black ones, then the rows -----------------------------------
        sta WSYNC
        lda #0
        sta VBLANK              ; 5
        lda MARK_SOUND_AUDC     ; in by now, with the picture
        sta AUDC1
        lda MARK_SOUND_AUDF
        sta AUDF1
        lda MARK_SOUND_AUDV
        sta AUDV1               ; 26
        jsr Delay12
        SLEEP 13                ; 51
        SAMPLE SAMPLES_VBLANK
        iny
        SAMPLE_LINES 1, SAMPLES_VBLANK
        ldy #0                  ; row 0
.row    ROW_LINE SAMPLES_A
        ROW_LINE SAMPLES_B
        iny                     ; 60
        cpy #FB_ROWS            ; 62
        bne .row                ; 65
        jmp MainLoop            ; 67

        IF . > $F100
          ECHO "the code runs into the picture at", .
          ERR
        ENDIF

; --- The picture: seven arrays, a page each, and the samples above them --------------
        MAC FB_ARRAY            ; its page, its name
        org {1}
{2}
        IF TEST_FRAME
        {2}_DATA
        ENDIF
        ds {1} + $80 - ., 0
        ENDM

; The test's samples: a line and the next are never the same.
TEST_VALUE SET 0
        MAC SAMPLE_ARRAY        ; its name, how many
{1}
        REPEAT {2}
        IF TEST_FRAME
TEST_VALUE SET (TEST_VALUE * 5 + 51) & 255
        .byte TEST_VALUE / 16
        ELSE
        .byte 0
        ENDIF
        REPEND
        ENDM

        FB_ARRAY $F100, FB_COLPF
        SAMPLE_ARRAY SAMPLES_A, 128
        FB_ARRAY $F200, FB_PF0L
        SAMPLE_ARRAY SAMPLES_B, 128
        FB_ARRAY $F300, FB_PF1L
        SAMPLE_ARRAY SAMPLES_VBLANK, 128
        FB_ARRAY $F400, FB_PF2L
        SAMPLE_ARRAY SAMPLES_BLANK, 128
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
        org MARK_SAMPLES
        .byte 0

; --- The hand-over -----------------------------------------------------------------
        org $FF00
        HANDOVER_ROUTINE        ; its 16 bytes in one page
HandoverGo
        HANDOVER_PREPARE
        HANDOVER_LEAVE

; --- VBLANK: the frame mark, and the board puts in the next frame; the counter ------
VerticalBlank
        sta WSYNC
        lda #0
        sta VSYNC               ; 5
        bit MARK_FRAME_1
        bit MARK_FRAME_2
        bit MARK_FRAME_3        ; 17
        ldy SET
        lda FRAMES              ; as long when it carries as when not
        clc
        adc #1
        sta FRAMES
        lda FRAMES+1
        adc #0
        sta FRAMES+1            ; 38
        SLEEP 13                ; 51
        SAMPLE SAMPLES_VBLANK
        iny

; --- The inputs, one read each: 0 is pressed ----------------------------------------
        sta WSYNC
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
        cmp WINDOW_FRAME,x      ; 47
        SLEEP 4                 ; 51
        SAMPLE SAMPLES_VBLANK
        iny

; --- The go word, after the frame's sends --------------------------------------------
        sta WSYNC
        HANDOVER_CHECK          ; 9
        jsr Delay24
        jsr Delay12
        SLEEP 6                 ; 51
        IF BREAK_CYCLE
        nop
        ENDIF
        lda SAMPLES_VBLANK,y
        IF !BREAK_SKIP
        sta AUDV0
        ENDIF
        iny
        SAMPLE_LINES VBLANK_LINES - 3, SAMPLES_VBLANK
        jmp Visible             ; 67

; --- `jsr` here takes 48, 24 or 12 cycles, itself included ---------------------------
Delay48 jsr Delay24
Delay24 jsr Delay12
Delay12 rts

        IF . > HANDOVER_TRIGGER + $E000
          ECHO "the code runs into the hand-over's trigger at", .
          ERR
        ENDIF
        org $FFFC
        .word Reset             ; RESET
        .word Reset             ; IRQ/BRK

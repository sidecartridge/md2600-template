; ---------------------------------------------------------------------------
; Text the board writes, in a plain 4 KB cartridge: five lines on one page, or
; twelve, streamed; or a picture, streamed. $F000-$FDFF is the page, the 6507 code that draws the text:
; the board writes it again (rp/src/textpage.c) in every VBLANK, while this
; program runs its own code at $FF00, and this program then runs it.
;
; Two kinds of text, by the page the board writes: 32 columns, where each
; frame draws half of every letter, or 12, steady. The players' places differ,
; so with each page the board leaves at TEXT_SETUP what the players need, and
; at TEXT_BACKGROUND the colour behind the text.
;
; With STREAMED=1, twelve lines: more code than the window holds, in six pieces
; of two lines that this program runs from two regions, A ($F000) and B
; ($F700), in turn. Each piece jumps to the other region, the last one to
; TextDone. While it runs one, the board writes the next piece in the other
; (rp/src/stream.c). It only moves forward: where it was, there is new code.
;
; With BITMAP=1 too, the pieces draw a picture 128 pixels wide in place of the
; text: a line of 32 columns a row (rp/src/bmpcode.c), after a line of its own,
; and one that clears the players. The page: docs/bitmap.md.
;
; The page, or the regions, take the input windows' and the command channel's
; places: this program sends nothing, and must not be served with the capture
; running.
;
; It hands the console over (handover.inc) and reads the frame mark. The page:
; docs/text.md. After vcs-rom-emulator's target/atari2600/src/txtrom.asm and
; txtstream.asm at commit fb74bc6; the hand-over and the background are not in it. The names
; txttool.py reads are its own.
;
; Build options (dasm -D...): TV_NTSC=1 for an NTSC frame (PAL otherwise);
; STREAMED=1, and BITMAP=1 with it, above.
; ---------------------------------------------------------------------------

        processor 6502
        include "vcs.h"
        include "macro.h"
        include "handover.inc"

        IFNCONST TV_NTSC
TV_NTSC = 0
        ENDIF

        IFNCONST STREAMED
STREAMED = 0
        ENDIF

        IFNCONST BITMAP
BITMAP = 0
        ENDIF

        IF STREAMED
SEGMENT_LINES   = 2
SEGMENTS        = 6
TEXT_LINES      = SEGMENT_LINES * SEGMENTS
        ELSE
TEXT_LINES      = 5
        ENDIF
GAP_LINES       = 2
        IF BITMAP
          IF TV_NTSC
BITMAP_ROWS     = 190           ; NTSC's 192 visible lines less those two
          ELSE
BITMAP_ROWS     = 192
          ENDIF
BITMAP_SEGMENT_ROWS = 24        ; bmpcode.py's: rows a piece
TEXT_SCANLINES  = 1 + BITMAP_ROWS + 1
        ELSE
TEXT_SCANLINES  = TEXT_LINES * (1 + 12 + 1 + GAP_LINES) ; 80, or 192
        ENDIF

        IF TV_NTSC
VBLANK_TIM      = 38            ; 37 lines with the players' 5
VISIBLE_LINES   = 192
OVERSCAN_TIM    = 35            ; 30 lines: 262 in all
        ELSE
VBLANK_TIM      = 47            ; 45 lines with the players' 5
VISIBLE_LINES   = 228
OVERSCAN_TIM    = 42            ; 36 lines: 312 in all
        ENDIF
EMPTY_LINES     = (VISIBLE_LINES - TEXT_SCANLINES) / 2 ; above, and below;
                                ; none on NTSC with twelve lines or a picture

TEXT_CODE       = $F000         ; the board's page, up to the mark page
REGION_A        = TEXT_CODE     ; or its two regions
REGION_B        = $F700
REGION_END      = $FE00
MARK_FRAME_1    = $FE10         ; the frame mark (markpage.h)
MARK_FRAME_2    = $FE20
MARK_FRAME_3    = $FE30
TEXT_BACKGROUND = $FEF3         ; the board's, with each page
TEXT_SETUP      = $FEF8         ; the players': their places (0 and 1), then
                                ; NUSIZ0, NUSIZ1, VDELP0, VDELP1, HMP0, HMP1
CODE_END        = $FFF0         ; the hand-over's trigger is read there
BORDERS         = %01110000     ; PF0: 12 pixels of black at each side, over
                                ; the marks the 32 columns leave there

; --- RIOT RAM --------------------------------------------------------------------
        seg.u vars
        org $80
        ds 2                    ; $80-$81: as the other ROMs, unused here
FRAMES          ds 2            ; $82-$83: frames since the last reset

; --- The board's code: in the image, empty lines -----------------------------------
; Of the pieces, the first two: the second is long, to the end of the picture.
        seg code
        org TEXT_CODE
        IF STREAMED
        include "streama.inc"
        org REGION_B
        include "streamb.inc"
        ELSE
        include "txtpage.inc"
        ENDIF

; --- The mark page: no code --------------------------------------------------------
        org $FE00
        ds TEXT_SETUP - ., 0    ; the go word among them: "stay"; black
        include "txtsetup.inc"  ; the first page's setup
        IF . != $FF00
          ECHO "the players' setup is not 8 bytes"
          ERR
        ENDIF

; --- The program: back from the page -------------------------------------------------
        org $FF00
TextDone
        IF EMPTY_LINES > 0
        ldx #EMPTY_LINES
.below  sta WSYNC
        dex
        bne .below
        ENDIF

; --- Overscan ----------------------------------------------------------------------
        lda #2
        sta VBLANK
        lda #OVERSCAN_TIM
        sta TIM64T
.owait  bit TIMINT
        bpl .owait
        sta WSYNC

; --- VSYNC: 3 lines --------------------------------------------------------------
MainLoop
        lda #2
        sta VBLANK
        sta VSYNC
        sta WSYNC
        sta WSYNC
        sta WSYNC
        lda #0
        sta VSYNC

; --- VBLANK: the frame mark, and the board writes the page; the go word -------------
        bit MARK_FRAME_1
        bit MARK_FRAME_2
        bit MARK_FRAME_3
        lda #VBLANK_TIM
        sta TIM64T
        inc FRAMES
        bne .counted
        inc FRAMES+1
.counted
        HANDOVER_CHECK
.vwait  bit TIMINT
        bpl .vwait

; --- The background and the players, as this frame's page needs them: 5 lines --------
        lda TEXT_BACKGROUND
        sta COLUBK
        lda TEXT_SETUP+0
        ldx #0
        jsr SetXPos
        lda TEXT_SETUP+1
        inx
        jsr SetXPos
        sta WSYNC
        sta HMOVE
        sta WSYNC
        sta HMCLR
        lda TEXT_SETUP+2
        sta NUSIZ0
        lda TEXT_SETUP+3
        sta NUSIZ1
        lda TEXT_SETUP+4
        sta VDELP0
        lda TEXT_SETUP+5
        sta VDELP1
        lda TEXT_SETUP+6
        sta HMP0
        lda TEXT_SETUP+7
        sta HMP1
        sta WSYNC
        lda #0
        sta VBLANK

; --- Visible lines: empty, the board's code, empty --------------------------------------
        IF EMPTY_LINES > 0
        ldx #EMPTY_LINES
.above  sta WSYNC
        dex
        bne .above
        ENDIF
        jmp TEXT_CODE

Reset
        CLEAN_START             ; all RAM 0, and the border black
        lda #BORDERS
        sta PF0
        lda #%00110001          ; the playfield reflected
        sta CTRLPF
        jmp MainLoop

; Player X (0 or 1) to pixel A, in one line: the PlusCart menu's routine.
SetXPos SUBROUTINE
        sec
        sta WSYNC
.loop   sbc #15
        bcs .loop
        eor #7
        asl
        asl
        asl
        asl
        sta HMP0,x
        sta.w RESP0,x
        rts

; --- The hand-over -----------------------------------------------------------------
HandoverGo
        HANDOVER_PREPARE
        HANDOVER_LEAVE

        HANDOVER_ROUTINE

        IF . > CODE_END
          ECHO "the program runs into the hand-over's trigger at", .
          ERR
        ENDIF

        org $FFFC
        .word Reset             ; RESET
        .word Reset             ; IRQ/BRK

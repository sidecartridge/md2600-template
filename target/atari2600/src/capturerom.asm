; ---------------------------------------------------------------------------
; The capture's demo (4 KB): the 6507 sends the board bytes, though the
; cartridge port carries no writes. A read of $FDxx sends the byte xx.
;
; Once a frame, in VBLANK, it sends BANDS colours in an echo command. The
; board answers in the page at $FC00, which it rewrites, and the kernel draws
; the colours from there, a band each: a rainbow that moves a band every 4
; frames. Black: no answer. The program then waits HOLD_FRAMES, over the 50 ms
; after which the board drops a broken command, and asks again. With no board
; the screen is always black.
;
; The one rule: a read of the command page is a byte sent, whoever makes it.
; Send with `cmp COMMAND_PAGE,x` only: one read, and the index never leaves
; the page. An index that crosses a page makes the 6507 read a wrong address
; first, and if that one is on the command page, a stray byte goes out.
;
; It hands the console over (handover.inc) and reads the frame mark, as every
; ROM the app serves. The page: docs/capture.md. After vcs-rom-emulator's
; target/atari2600/src/chanrom.asm at commit b2e657c, its test of the same.
;
; Build option (dasm -D...): TV_NTSC=1 for an NTSC frame (PAL otherwise).
; ---------------------------------------------------------------------------

        processor 6502
        include "vcs.h"
        include "macro.h"
        include "handover.inc"

        IFNCONST TV_NTSC
TV_NTSC = 0
        ENDIF

        IF TV_NTSC
VBLANK_TIM      = 43            ; 37 lines with the WSYNC after it
VISIBLE_LINES   = 192
OVERSCAN_TIM    = 35            ; 30 lines: 262 in all
HOLD_FRAMES     = 4             ; with the frames around it, 6: 100 ms
        ELSE
VBLANK_TIM      = 52            ; 45 lines
VISIBLE_LINES   = 228
OVERSCAN_TIM    = 42            ; 36 lines: 312 in all
HOLD_FRAMES     = 4             ; with the frames around it, 6: 120 ms
        ENDIF

BANDS           = 12
BAND_LINES      = VISIBLE_LINES / BANDS

MARK_FRAME_1    = $FE10         ; the frame mark (markpage.h)
MARK_FRAME_2    = $FE20
MARK_FRAME_3    = $FE30

; The channel (rp/src/include/chancore.h).
COMMAND_PAGE    = $FD00         ; a read of $FDxx sends xx
REPLY_SEED      = $FC00         ; the token for the next command
REPLY_TOKEN     = $FC01         ; the token of the command answered last
REPLY_DATA      = $FC03
HEADER_FIRST    = $AB
HEADER_SECOND   = $CD
CMD_ECHO        = $01           ; the payload comes back

; --- RIOT RAM --------------------------------------------------------------------
        seg.u vars
        org $80
        ds 2                    ; $80-$81: as the other ROMs, unused here
FRAMES          ds 2            ; $82-$83: frames since the last reset
SHOWN           ds 1            ; $84: $FF, the colours answered; 0, black
TOKEN           ds 1            ; $85: the last command's token
ASKED           ds 1            ; $86: 1 when a command waits for its answer
HOLD            ds 1            ; $87: frames to wait before asking again
SUM             ds 1            ; $88: the checksum so far
FIRST           ds 1            ; $89: the first band's colour in Rainbow
        IF . > HANDOVER_RAM
          ECHO "the variables run into the hand-over's RAM at", .
          ERR
        ENDIF

; Send X.
        MAC SEND
        cmp COMMAND_PAGE,x
        ENDM

; --- The ROM ----------------------------------------------------------------------
        seg code
        org $F000

Reset
        CLEAN_START             ; all RAM 0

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
        lda FRAMES              ; every 4 frames the bands move up one
        and #3
        bne .still
        ldx FIRST
        inx
        cpx #BANDS
        bne .first
        ldx #0
.first  stx FIRST
.still

; --- The answer to the last frame's command ----------------------------------------
        lda HOLD
        beq .look
        dec HOLD
        jmp Quiet
.look   lda ASKED
        beq Ask                 ; nothing asked yet
        lda REPLY_TOKEN         ; answered: it names our token...
        cmp TOKEN
        bne .none
        lda REPLY_SEED          ; ...and the next one is out
        cmp TOKEN
        beq .none
        lda #$FF
        sta SHOWN
        jmp Ask
.none   lda #0
        sta SHOWN
        sta ASKED
        lda #HOLD_FRAMES
        sta HOLD
        jmp Quiet

; --- The command: $AB $CD, token, command, size, payload, checksum -------------------
Ask     lda REPLY_SEED
        sta TOKEN
        lda #1
        sta ASKED
        ldx #HEADER_FIRST
        SEND
        ldx #HEADER_SECOND
        SEND
        ldx TOKEN
        SEND
        ldx #CMD_ECHO
        SEND
        ldx #BANDS              ; the payload's size
        SEND
        lda TOKEN               ; the sum of all but the header
        clc
        adc #CMD_ECHO + BANDS
        sta SUM
        ldy FIRST               ; the payload: all of Rainbow, from FIRST on
.colour ldx Rainbow,y
        SEND
        txa
        clc
        adc SUM
        sta SUM
        iny
        cpy #BANDS
        bne .next
        ldy #0
.next   cpy FIRST
        bne .colour
        ldx SUM
        SEND

; --- The go word, after the frame's sends --------------------------------------------
Quiet
        HANDOVER_CHECK
.vwait  bit TIMINT
        bpl .vwait
        sta WSYNC
        lda #0
        sta VBLANK

; --- Visible lines: the board's answer, a colour a band -----------------------------
        ldy #0
.band   lda REPLY_DATA,y        ; 21 cycles from the WSYNC: before the picture
        and SHOWN
        sta COLUBK
        ldx #BAND_LINES
.line   sta WSYNC
        dex
        bne .line
        iny
        cpy #BANDS
        bne .band

; --- Overscan ----------------------------------------------------------------------
        lda #2
        sta VBLANK
        lda #OVERSCAN_TIM
        sta TIM64T
.owait  bit TIMINT
        bpl .owait
        sta WSYNC
        jmp MainLoop

; --- The colours: each palette's hues in the rainbow's order, no grey ----------------
Rainbow
        IF TV_NTSC
        .byte $18, $28, $38, $48, $58, $68, $78, $88, $98, $A8, $B8, $C8
        ELSE
        .byte $28, $48, $68, $88, $A8, $C8, $D8, $B8, $98, $78, $58, $38
        ENDIF

; --- The hand-over -----------------------------------------------------------------
HandoverGo
        HANDOVER_PREPARE
        HANDOVER_LEAVE

        align 16                ; the routine's 16 bytes in one page
        HANDOVER_ROUTINE

        IF . > $F800
          ECHO "the code runs into the pages the board captures at", .
          ERR
        ENDIF

        org $F800               ; the input windows (windows.inc), which the
        ds $400, 0              ; board takes too: no code and no data

        org $FC00               ; the board's answers, then the command page:
        ds $200, 0              ; no code and no data
        org $FE00               ; the mark page: the marks and the go word
        .byte 0
        org HANDOVER_GO
        .byte 0                 ; "stay"

        org $FFFC
        .word Reset             ; RESET
        .word Reset             ; IRQ/BRK

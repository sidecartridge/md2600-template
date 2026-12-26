; ---------------------------------------------------------------------------
; The banked text's demo: twelve lines of text the board writes. An F4
; cartridge, 8 banks of 4 KB: bank 0 holds this program, and banks 1 to 6 a
; page each, the 6507 code that draws two lines. The board writes the pages
; (rp/src/text.c) and copies them here once a frame, on the switch back to
; bank 0; this program only runs them, one after the other.
;
; Two kinds of text, by the pages the board writes: 32 columns, where each
; frame draws half of every letter, or 12, steady. The players' places differ,
; so with each frame's pages the board leaves at TEXT_SETUP what the players
; need, and at TEXT_BACKGROUND the colour behind the text.
;
; From one bank to another through a hop, as banksrom.asm: `bit $FFF4+k`, then
; a `jmp` read from bank k. A page ends with a jump to the next bank's hop, the
; last one to bank 0's. A hotspot is only ever read, and only by a hop.
;
; It sends the joysticks, the fire buttons and the switches through the input
; windows (windows.inc), as inputrom.asm: $F800-$FDFF is free in every bank.
; From the switch to bank 0 to those sends the board has its time: 2 ms.
;
; It hands the console over (handover.inc) and reads the frame mark, both from
; bank 0. The page: docs/text.md. After rp2350-booster-bootloader's
; target/atari2600/src/menurom.asm at commit a0dd028, Booster's menu, and
; vcs-rom-emulator's target/atari2600/src/txtbank.asm at commit fb74bc6. The
; names txttool.py reads are theirs.
;
; Build options (dasm -D...): TV_NTSC=1 for an NTSC frame (PAL otherwise).
; COMMANDS=1: the command channel's demo, which is this program and
; commanddemo.inc.
; ---------------------------------------------------------------------------

        processor 6502
        include "vcs.h"
        include "macro.h"
        include "handover.inc"
        include "windows.inc"
        include "txtshape.inc"  ; txttool.py's: PAGE_BANKS, TEXT_LINES,
                                ; TEXT_PAGE_END, where a page must end

        IFNCONST TV_NTSC
TV_NTSC = 0
        ENDIF
        IFNCONST COMMANDS
COMMANDS = 0
        ENDIF

GAP_LINES       = 2
TEXT_SCANLINES  = TEXT_LINES * (1 + 12 + 1 + GAP_LINES) ; 192

        IF TV_NTSC
VBLANK_TIM      = 38            ; 37 lines with the players' 5
VISIBLE_LINES   = 192
OVERSCAN_TIM    = 35            ; 30 lines: 262 in all
        ELSE
VBLANK_TIM      = 47            ; 45 lines with the players' 5
VISIBLE_LINES   = 228
OVERSCAN_TIM    = 42            ; 36 lines: 312 in all
        ENDIF
EMPTY_LINES     = (VISIBLE_LINES - TEXT_SCANLINES) / 2 ; above, and below

MARK_FRAME_1    = $FE10         ; the frame mark (markpage.h)
MARK_FRAME_2    = $FE20
MARK_FRAME_3    = $FE30
TEXT_BACKGROUND = $FEF3         ; the board's, with each frame's pages
TEXT_SETUP      = $FEF8         ; the players': their places (0 and 1), then
                                ; NUSIZ0, NUSIZ1, VDELP0, VDELP1, HMP0, HMP1

HOTSPOT         = $FFF4         ; + bank
TEXT_CODE       = $F000         ; each bank's page
TRAMP_BASE      = $FF80         ; the hop to bank k at TRAMP_BASE + 6k
TRAMP_SIZE      = 6
BORDERS         = %01110000     ; PF0: 12 pixels of black at each side, over
                                ; the marks the 32 columns leave there

; --- RIOT RAM --------------------------------------------------------------------
        seg.u vars
        org $80
        ds 2                    ; $80-$81: as the other ROMs, unused here
FRAMES          ds 2            ; $82-$83: frames since the last reset
TMP             ds 1
        IF COMMANDS
        include "command.inc"
COMMAND_TOKEN   ds 1
COMMAND_TMP     ds 1
ASKED           ds 1            ; the command that waits for its answer, or 0
WAIT            ds 1            ; frames until it is asked again
LATE            ds 1            ; not 0: its answer is not looked at
PRETEND         ds 1            ; the same for all of a press
VALUE           ds 1
COUNT           ds 1            ; the presses of fire
FIRE            ds 1            ; INPT4's bit 7 as last seen: 0 is pressed, so
                                ; a button held from the menu does not count
        ENDIF

; --- A bank's end, the same in all: the hops, the reset, the vectors ------------------
        MAC BANK_END
        IF . > TRAMP_BASE
          ECHO "bank", {1}, "runs into the hops at", .
          ERR
        ENDIF
        ds TRAMP_BASE - ., 0
        bit HOTSPOT             ; to bank 0, the program
        jmp TextDone
.bank   SET 1
        REPEAT 7                ; to banks 1 to 7
        bit HOTSPOT + .bank
        jmp TEXT_CODE
.bank   SET .bank + 1
        REPEND
Start   SET .                   ; the reset, whatever bank is mapped
        bit HOTSPOT
        jmp Reset
        ds $FFFC - ., 0         ; the hotspots among them
        .word Start             ; RESET
        .word Start             ; IRQ/BRK
        ENDM

; --- A bank with a page, for txtpages.inc: PAGE_START n, the page, PAGE_END n ----------
        MAC PAGE_START
        org {1} * $1000
        rorg $F000
        ENDM

        MAC PAGE_END
        BANK_END {1}
        ENDM

        seg code
        org $0000
        rorg $F000
; --- Bank 0: back from the last page, and the board's page work begins ------------------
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
        IF COMMANDS
        jsr AskBoard
        ENDIF

; --- The go word, after the frame's sends --------------------------------------------
        HANDOVER_CHECK
        lda TEXT_BACKGROUND
        sta COLUBK
.vwait  bit TIMINT
        bpl .vwait

; --- The players, as this frame's pages need them: 5 lines -----------------------------
        lda TEXT_SETUP+0
        ldx #0
        jsr SetXPos
        lda TEXT_SETUP+1
        ldx #1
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

; --- Visible lines: empty, the board's pages, empty -------------------------------------
        IF EMPTY_LINES > 0
        ldx #EMPTY_LINES
.above  sta WSYNC
        dex
        bne .above
        ENDIF
        jmp TRAMP_BASE + TRAMP_SIZE

Reset
        CLEAN_START             ; all RAM 0, and the border black
        lda #0
        sta SWACNT              ; the joysticks' port reads
        IF COMMANDS
        lda #CMD_HELLO          ; the first frame asks it: nothing sent yet, so
        sta ASKED               ; no answer to look at
        lda #1
        sta LATE
        sta WAIT
        ENDIF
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
        IF >.loop != >SetXPos
          ECHO "SetXPos's loop crosses a page: a cycle more"
          ERR
        ENDIF

        IF COMMANDS
        include "commanddemo.inc"
        ENDIF

; --- The hand-over -----------------------------------------------------------------
HandoverGo
        HANDOVER_PREPARE
        HANDOVER_LEAVE

        align 16                ; the routine's 16 bytes in one page
        HANDOVER_ROUTINE

        IF . > TEXT_PAGE_END
          ECHO "the program runs into the input windows at", .
          ERR
        ENDIF
        IF COMMANDS
        ds REPLY_SEED - ., 0
        .byte NO_SEED           ; until the board starts the channel
        ENDIF
        ds TEXT_BACKGROUND - ., 0 ; the windows, the channel's pages, the marks
        .byte 0                 ; black
        ds TEXT_SETUP - ., 0    ; the go word among them: "stay"
        include "txtsetup.inc"  ; the first pages' setup
        BANK_END 0

; --- Banks 1 to 6: the pages. In the image, twelve empty lines --------------------------
        include "txtpages.inc"

; --- Bank 7: free ------------------------------------------------------------------
        org $7000
        rorg $F000
        BANK_END 7

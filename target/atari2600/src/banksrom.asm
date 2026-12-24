; ---------------------------------------------------------------------------
; The bank switching's demo: an F4 cartridge, 8 banks of 4 KB. The 6507 sees
; one bank at a time, at $F000-$FFFF, and a read of $FFF4+k maps bank k.
;
; Each bank draws one band of the picture with its own code, then jumps to
; the next one's; bank 0 also holds the program. The bands change colour
; because the board rewrites a byte of each bank's code, once a frame, while
; bank 0 is mapped and nothing switches (rp/src/banksdemo.c). With no board
; they stand still.
;
; From one bank to another the 6507 goes through a hop, the same bytes at the
; same address in every bank: `bit $FFF4+k` maps bank k, and the next
; instruction is read from the new bank. 10 cycles.
;
; The one rule: a hotspot ($FFF4-$FFFB) is only ever read, and only to switch.
; Never written: the ROM drives the bus at the same time. No code and no data
; there, and no index that can reach it: any read switches.
;
; It hands the console over (handover.inc) and reads the frame mark, both from
; bank 0. The page: docs/bank-switching.md. After vcs-rom-emulator's
; target/atari2600/src/txtbank.asm at commit fb74bc6, its banked text.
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

BANDS           = 8             ; a bank each
        IF TV_NTSC
VBLANK_TIM      = 43            ; 37 lines with the WSYNC after it
BAND_LINES      = 24            ; 192 in all
OVERSCAN_TIM    = 34            ; 29 lines, and the one before: 262 in all
        ELSE
VBLANK_TIM      = 57            ; 49 lines: PAL's 45, and the 4 left over
BAND_LINES      = 28            ; 224 in all
OVERSCAN_TIM    = 41            ; 35 lines, and the one before: 312 in all
        ENDIF

MARK_FRAME_1    = $FE10         ; the frame mark (markpage.h)
MARK_FRAME_2    = $FE20
MARK_FRAME_3    = $FE30

HOTSPOT         = $FFF4         ; + bank
BAND            = $F001         ; each bank's band
HOPS            = $FF80         ; the hop to bank k at HOPS + HOP_SIZE * k
HOP_SIZE        = 6

; --- RIOT RAM: the same whatever bank is mapped ------------------------------------
        seg.u vars
        org $80
        ds 2                    ; $80-$81: as the other ROMs, unused here
FRAMES          ds 2            ; $82-$83: frames since the last reset

; --- A bank's start, its number and its band: BANK number, colour ---------------------
        MAC BANK
        org {1} * $1000
        rorg $F000
        .byte {1}               ; by which the board's bench tells the banks apart
        lda #{2}                ; $F002: the board rewrites it
        sta COLUBK              ; 19 cycles from the WSYNC: before the picture
        ldx #BAND_LINES
.line   sta WSYNC
        dex
        bne .line
        IF {1} == BANDS - 1
        jmp HOPS                ; the last one: back to bank 0
        ELSE
        jmp HOPS + HOP_SIZE * [{1} + 1]
        ENDIF
        ENDM

; --- A bank's end, the same in all: the hops, the reset, the vectors ------------------
        MAC BANK_END
        IF . > $FE00            ; the mark page: empty in every bank
          ECHO "bank", {1}, "runs into the mark page at", .
          ERR
        ENDIF
        ds $FE00 - ., {1}       ; free: the bank's number again
        ds HOPS - ., 0
        bit HOTSPOT             ; to bank 0, the program
        jmp Overscan
.bank   SET 1
        REPEAT BANDS - 1        ; to banks 1 to 7, their bands
        bit HOTSPOT + .bank
        jmp BAND
.bank   SET .bank + 1
        REPEND
Start   SET .                   ; the reset, whatever bank is mapped
        bit HOTSPOT
        jmp Reset
        ds $FFFC - ., 0         ; the hotspots among them
        .word Start             ; RESET
        .word Start             ; IRQ/BRK
        ENDM

        seg code
; --- Bank 0: the first band, then the program ----------------------------------------
        BANK 0, HUE_0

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

; --- VBLANK: the frame mark, the counter, the go word --------------------------------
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
        sta WSYNC
        lda #0
        sta VBLANK

; --- Visible lines: the band of every bank --------------------------------------------
        jmp BAND

; --- Overscan: back in bank 0, and the board's page work begins -------------------------
; From here to the first band's end nothing switches: the board has that time.
Overscan
        lda #2
        sta VBLANK              ; 19 cycles from the WSYNC: before the picture
        sta WSYNC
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

        BANK_END 0

; --- Banks 1 to 7: a band each, and room for 3.5 KB of your own --------------------------
        BANK 1, HUE_1
        BANK_END 1
        BANK 2, HUE_2
        BANK_END 2
        BANK 3, HUE_3
        BANK_END 3
        BANK 4, HUE_4
        BANK_END 4
        BANK 5, HUE_5
        BANK_END 5
        BANK 6, HUE_6
        BANK_END 6
        BANK 7, HUE_7
        BANK_END 7

; --- The colours in the image: rp/src/banksdemo.c has the same ----------------------------
        IF TV_NTSC
HUE_0 = $18
HUE_1 = $28
HUE_2 = $48
HUE_3 = $58
HUE_4 = $78
HUE_5 = $88
HUE_6 = $A8
HUE_7 = $C8
        ELSE
HUE_0 = $28
HUE_1 = $48
HUE_2 = $68
HUE_3 = $88
HUE_4 = $C8
HUE_5 = $D8
HUE_6 = $98
HUE_7 = $58
        ENDIF

; ---------------------------------------------------------------------------
; The command channel from the 6507: a command sent, and its answer looked at
; in a later frame. Nothing here waits. The page: docs/command-channel.md; the
; board's side: rp/src/include/commands.h and chancore.h.
;
;       COMMAND_BEGIN #$10, #1  ; the command, the payload's size
;       ldx VALUE
;       COMMAND_BYTE            ; X: as many as the size says
;       COMMAND_END
;   and from the next frame on:
;       COMMAND_ANSWERED NotYet ; there when the answer has not come: a label
;                               ; with no dot, as a macro's dots are its own
;       lda REPLY_DATA          ; REPLY_SIZE bytes from here
;
; The program has two bytes of RAM, COMMAND_TOKEN and COMMAND_TMP. From BEGIN to
; END, A is the checksum: load the payload in X, with ldx only. Binary mode (cld).
; $FC00-$FDFF: no code and no data, in any bank, but NO_SEED at REPLY_SEED in the
; bank that asks. A command sent before the board starts the channel is lost, and
; its token is that byte: 0 would be the token the board's first page names as
; answered, and the program would never ask again.
;
; After target/atari2600/src/chanrom.asm of vcs-rom-emulator
; (github.com/sidecartridge/vcs-rom-emulator) at commit 644535f.
; ---------------------------------------------------------------------------

COMMAND_PAGE    = $FD00         ; a read of $FDxx sends xx
REPLY_SEED      = $FC00         ; the token for the next command
REPLY_TOKEN     = $FC01         ; the token of the command answered last
REPLY_SIZE      = $FC02         ; the answer's bytes, 0 to 253
REPLY_DATA      = $FC03
NO_SEED         = $FF

        MAC COMMAND_BEGIN
        ldx #$AB                ; the header
        cmp COMMAND_PAGE,x      ; one read, and no page crossed: X is sent
        ldx #$CD
        cmp COMMAND_PAGE,x
        ldx REPLY_SEED
        stx COMMAND_TOKEN
        cmp COMMAND_PAGE,x
        ldx {1}
        cmp COMMAND_PAGE,x
        ldx {2}
        cmp COMMAND_PAGE,x
        lda COMMAND_TOKEN
        clc
        adc {1}
        clc
        adc {2}
        ENDM

        MAC COMMAND_BYTE
        cmp COMMAND_PAGE,x
        stx COMMAND_TMP
        clc
        adc COMMAND_TMP
        ENDM

        MAC COMMAND_END
        tax
        cmp COMMAND_PAGE,x
        ENDM

        MAC COMMAND_ANSWERED    ; it names our token, and the next one is out
        lda REPLY_TOKEN
        cmp COMMAND_TOKEN
        bne {1}
        lda REPLY_SEED
        cmp COMMAND_TOKEN
        beq {1}
        ENDM

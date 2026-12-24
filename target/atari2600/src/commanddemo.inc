; ---------------------------------------------------------------------------
; The command channel's demo: what textrom.asm, which shows the board's text,
; asks the board. One command at a time, and its answer in a later frame:
;
; - at the start, "hello": the board's build ID comes back, and the program
;   sends what it read to the board's log, which the board puts on the TV;
; - at each press of fire, "add 1", then "the count is N".
;
; With no answer in ANSWER_FRAMES it asks again. With the joystick down when
; fire is pressed it does not look at the first answer, as if that were late,
; and asks again too: the board does each command twice.
; ---------------------------------------------------------------------------

CMD_HELLO       = $02           ; the channel's own (channel.h)
CMD_LOG         = $80
CMD_ADD         = $10           ; the demo's (commanddemo.h)
CMD_COUNT       = $11
LOG_BYTES       = 32            ; a line on the TV
ANSWER_FRAMES   = 6             ; from one try to the next: over the 50 ms in
                                ; which the board drops a broken command

; Once a frame, in VBLANK, after the inputs.
AskBoard SUBROUTINE
        lda ASKED
        beq .idle
        lda LATE
        bne AskWaiting
        COMMAND_ANSWERED AskWaiting
        ldx ASKED
        lda #0
        sta ASKED
        cpx #CMD_HELLO
        bne .counts
        jmp .log
.counts cpx #CMD_ADD
        bne .done
        lda PRETEND
        sta LATE
        lda #CMD_COUNT
        bne .ask

AskWaiting
        dec WAIT
        bne .done
        lda #0
        sta LATE
        lda ASKED               ; again
        bne .ask

.idle   lda INPT4               ; player 0's fire: 0 is pressed
        and #$80
        cmp FIRE
        beq .done
        sta FIRE
        tax
        bne .done               ; released
        inc COUNT
        lda SWCHA
        and #$20                ; player 0's down
        eor #$20
        sta PRETEND
        sta LATE
        lda #CMD_ADD

; --- A command, A its number ---------------------------------------------------------
.ask    sta ASKED
        ldx #ANSWER_FRAMES
        stx WAIT
        cmp #CMD_HELLO
        beq .hello
        ldx #1                  ; "add 1"
        cmp #CMD_ADD
        beq .value
        ldx COUNT               ; "the count is COUNT"
.value  stx VALUE
        COMMAND_BEGIN ASKED, #1
        ldx VALUE
        COMMAND_BYTE
        COMMAND_END
.done   rts

.hello  COMMAND_BEGIN #CMD_HELLO, #0
        COMMAND_END
        rts

; --- What hello answered, to the log: one-way, no answer to wait for ------------------
.log    ldx REPLY_SIZE
        beq .done
        cpx #LOG_BYTES + 1
        bcc .fits
        ldx #LOG_BYTES
.fits   stx VALUE
        COMMAND_BEGIN #CMD_LOG, VALUE
        ldy #0
.byte   ldx REPLY_DATA,y
        COMMAND_BYTE
        iny
        cpy VALUE
        bne .byte
        COMMAND_END
        rts

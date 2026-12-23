; From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
; target/atari2600/src/windows.inc at commit 3ad0d6d, unchanged.
; ---------------------------------------------------------------------------
; The cartridge window's signalling pages: a read of a page's address + a
; value sends that value to the RP, its meaning the page's (the board's core
; 1 captures the reads). A ROM that sends through them keeps the pages free
; of code and data. Send with one read and no dummy: `cmp PAGE,x` (X the
; value; no page crossed). The RP's side: rp/src/include/windows.h;
; tools/dev/windows_check.py checks the two agree.
; ---------------------------------------------------------------------------

WINDOW_FRAME    = $F800         ; the frame counter's low byte, sent last:
                                ; the frame's set is complete
WINDOW_SWCHB    = $F900         ; the front switches (SWCHB)
WINDOW_FIRE     = $FA00         ; bit 7 player 0's fire (INPT4 bit 7), bit 6
                                ; player 1's (INPT5 bit 7); 0 pressed
WINDOW_SWCHA    = $FB00         ; both joysticks (SWCHA): player 0 in bits
                                ; 7-4 (right, left, down, up), player 1 in
                                ; 3-0; 0 pressed

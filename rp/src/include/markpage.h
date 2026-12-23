/**
 * File: markpage.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The mark page, $FE00-$FEFF of the ROM the board serves: the
 * page where the 2600 program and the board signal each other. It holds no
 * code. The program reads a mark's address to say something happened, and the
 * board writes a byte there for the program to read. This header is the one
 * list of what is in use; tools/dev/markpage_check.py checks every ROM
 * against it. A new shared byte gets its name here first.
 *
 *   $FE10, $FE20, $FE30   the frame mark: read in this order, once a frame,
 *                         right after VSYNC (frame.h). The board watches the
 *                         first; the checks on the emulator, all three
 *   $FE40, $FE50, $FE60   the fail mark: read the same way, by a ROM that
 *                         checks itself and has failed
 *   $FEF4                 the go word, the board's (handover.h)
 *
 * Offsets are A0-A11, from the start of the 4 KB bank.
 */

#ifndef MARKPAGE_H
#define MARKPAGE_H

#include "handover.h"

#define MARKPAGE_FRAME_1 0xE10U
#define MARKPAGE_FRAME_2 0xE20U
#define MARKPAGE_FRAME_3 0xE30U
#define MARKPAGE_FAIL_1 0xE40U
#define MARKPAGE_FAIL_2 0xE50U
#define MARKPAGE_FAIL_3 0xE60U
#define MARKPAGE_GO HANDOVER_GO_OFFSET

#endif  // MARKPAGE_H

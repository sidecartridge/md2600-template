/**
 * File: inputdemo.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The input windows' demo, the board's side: each input the
 * player holds is a band lit on the TV. The 2600 program (inputrom.asm) sends
 * the inputs and draws 15 colours; which ones, the board decides here. The
 * page: docs/input-windows.md.
 */

#ifndef INPUTDEMO_H
#define INPUTDEMO_H

#include "romemul.h"
#include "tvsetting.h"

// When frame_poll() says so: the bands' colours for the last inputs taken,
// written into `rom`, the program being served.
void inputdemo_frame(RomemulEntry* rom, tv_standard_t standard);

#endif  // INPUTDEMO_H

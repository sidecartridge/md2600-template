/**
 * File: hidden_score.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: snake.c with one fault, for the build that must fail
 * tests/emu/app_test.py: the score is not lit while the sound of a food plays.
 * The game's last picture is right: only those saved before it show the fault.
 */

#include <string.h>

#include "include/fb.h"

#define SCORE_TOP 5U  // snake.c's MARGIN_ROWS, and its SCORE_ROWS
#define SCORE_TALL 15U
#define EAT_AUDC 4U

static void showWithFault(void) {
  if (fbPicture.sound.audc == EAT_AUDC && fbPicture.sound.audv != 0U) {
    memset(fbPicture.cells[SCORE_TOP], 0, sizeof(fbPicture.cells[0]) * SCORE_TALL);
  }
  fb_show();
}
#define fb_show() showWithFault()
#include "../rp/src/snake.c"

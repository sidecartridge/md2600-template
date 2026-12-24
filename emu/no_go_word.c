/**
 * File: no_go_word.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: main.c where the 2600 program is never told to leave, for
 * tests/emu/app_test.py: no trigger comes, as from a ROM without the
 * hand-over, and SELECT must change nothing.
 */

#include "include/handover.h"

#define handover_go(bank) ((void)(bank))
#include "../rp/src/main.c"

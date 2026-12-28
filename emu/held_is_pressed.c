/**
 * File: held_is_pressed.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: inputtest.c with one fault, for the build that must fail
 * tests/emu/app_test.py: a button that is held is a press again in every look.
 */

#define PRESSED(before, now) (((now) & 0x80U) == 0U)
#include "../rp/src/inputtest.c"

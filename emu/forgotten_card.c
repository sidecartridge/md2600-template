/**
 * File: forgotten_card.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: carddemo.c with one fault, for the build that must fail
 * tests/emu/app_test.py: once mounted, nobody asks whether the card is there.
 */

#include "../rp/src/include/sdcard.h"
#define sdcard_pollRemount() ((void)0)
#include "../rp/src/carddemo.c"

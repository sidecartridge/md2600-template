/**
 * File: stale_setup.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: text.c with one fault, for the build that must fail
 * tests/emu/app_test.py: the pages change from 32 columns to 12, and the
 * players' setup stays as 32 columns need it.
 */

#include "include/txtgen.h"

#define txtgen_setup(out, columns, parity) txtgen_setup(out, 32, parity)
#include "../rp/src/text.c"

/**
 * File: wrong_entry.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: menu.c with a fault, for tests/emu/app_test.py: fire starts the
 * demo above the cursor, as when the menu's own entry is forgotten in the
 * count. The menu's check must fail with it.
 */

#include "include/demos.h"

#define demos_goTo(number) demos_goTo((number)-1U)
#include "../rp/src/menu.c"

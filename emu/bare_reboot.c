/**
 * File: bare_reboot.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: main.c with one fault, for the build that must fail
 * tests/emu/app_test.py: SELECT reboots the board under the running console,
 * with no hand-over. The 6507 reads a cartridge that serves nothing.
 */

#include "include/frame.h"

#define frame_consoleRunning() false
#include "../rp/src/main.c"

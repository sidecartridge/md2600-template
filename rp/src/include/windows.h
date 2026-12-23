/**
 * File: windows.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The cartridge window's signalling pages, as
 * md-framebuffer-template's ROM3 windows on the ST: a read of a page's
 * address + a value sends that value to the RP, its meaning the page's.
 * Pages are A8-A11 of the cartridge window ($Fp00). The 6507's side:
 * target/atari2600/src/windows.inc; tools/dev/windows_check.py checks the
 * two agree.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/include/windows.h at commit 3ad0d6d, unchanged.
 */

#ifndef WINDOWS_H
#define WINDOWS_H

#define WINDOW_FRAME_PAGE 0x8U  // the frame counter's low byte, sent last
#define WINDOW_SWCHB_PAGE 0x9U  // the front switches (SWCHB)
#define WINDOW_FIRE_PAGE 0xAU   // bit 7 player 0's fire, bit 6 player 1's
#define WINDOW_SWCHA_PAGE 0xBU  // both joysticks (SWCHA)

// The input pages, consecutive.
#define WINDOW_INPUT_FIRST WINDOW_FRAME_PAGE
#define WINDOW_INPUT_COUNT 4U

#endif  // WINDOWS_H

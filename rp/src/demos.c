/**
 * File: demos.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The table of the app's demos (see demos.h). A new demo is an
 * entry at its end.
 */

#include "include/demos.h"

#include <assert.h>
#include <stddef.h>

#include "include/banks_firmware.h"
#include "include/banks_ntsc_firmware.h"
#include "include/banksdemo.h"
#include "include/bitmap_firmware.h"
#include "include/bitmap_ntsc_firmware.h"
#include "include/bitmapdemo.h"
#include "include/budgetdemo.h"
#include "include/capture_firmware.h"
#include "include/capture_ntsc_firmware.h"
#include "include/carddemo.h"
#include "include/command_firmware.h"
#include "include/command_ntsc_firmware.h"
#include "include/commanddemo.h"
#include "include/digitsdemo.h"
#include "include/effectdemo.h"
#include "include/fb_firmware.h"
#include "include/fb_ntsc_firmware.h"
#include "include/fbdemo.h"
#include "include/fbsound_firmware.h"
#include "include/fbsound_ntsc_firmware.h"
#include "include/hand_firmware.h"
#include "include/hand_ntsc_firmware.h"
#include "include/input_firmware.h"
#include "include/input_ntsc_firmware.h"
#include "include/inputdemo.h"
#include "include/inputtest.h"
#include "include/ledsdemo.h"
#include "include/menu.h"
#include "include/netdemo.h"
#include "include/pmoddemo.h"
#include "include/radiodemo.h"
#include "include/sampledemo.h"
#include "include/settingsdemo.h"
#include "include/snake.h"
#include "include/text_firmware.h"
#include "include/text_ntsc_firmware.h"
#include "include/textdemo.h"
#include "include/textpage_firmware.h"
#include "include/textpage_ntsc_firmware.h"
#include "include/textpagedemo.h"
#include "include/textstream_firmware.h"
#include "include/textstream_ntsc_firmware.h"
#include "include/textstreamdemo.h"

static_assert(HAND_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  HAND_NTSC_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  CAPTURE_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  CAPTURE_NTSC_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  INPUT_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  INPUT_NTSC_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  FB_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  FB_NTSC_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  FBSOUND_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  FBSOUND_NTSC_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  TEXTPAGE_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  TEXTPAGE_NTSC_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  TEXTSTREAM_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  TEXTSTREAM_NTSC_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  BITMAP_ROM_SIZE == ROMEMUL_ROM_SIZE &&
                  BITMAP_NTSC_ROM_SIZE == ROMEMUL_ROM_SIZE,
              "a ROM must be 4 KB");
static_assert(BANKS_ROM_SIZE == DEMOS_ROM_MAX &&
                  BANKS_NTSC_ROM_SIZE == DEMOS_ROM_MAX &&
                  TEXT_ROM_SIZE == DEMOS_ROM_MAX &&
                  TEXT_NTSC_ROM_SIZE == DEMOS_ROM_MAX &&
                  COMMAND_ROM_SIZE == DEMOS_ROM_MAX &&
                  COMMAND_NTSC_ROM_SIZE == DEMOS_ROM_MAX,
              "a banked ROM must be 8 banks of 4 KB");

const Demo demos[] = {
    // The menu: textrom.asm draws any text.
    {.name = "The menu",
     .rom = {[TV_PAL] = text_rom, [TV_NTSC] = text_ntsc_rom},
     .banks = BANKS_F4_COUNT,
     .sends = true,
     .start = menu_start,
     .poll = menu_poll},
    // docs/hand-over.md
    {.name = "The hand-over",
     .rom = {[TV_PAL] = hand_rom, [TV_NTSC] = hand_ntsc_rom},
     .banks = 1},
    // docs/capture.md
    {.name = "The capture",
     .rom = {[TV_PAL] = capture_rom, [TV_NTSC] = capture_ntsc_rom},
     .banks = 1,
     .sends = true},
    // docs/input-windows.md
    {.name = "The input windows",
     .rom = {[TV_PAL] = input_rom, [TV_NTSC] = input_ntsc_rom},
     .banks = 1,
     .sends = true,
     .frame = inputdemo_frame},
    // docs/bank-switching.md
    {.name = "Bank switching",
     .rom = {[TV_PAL] = banks_rom, [TV_NTSC] = banks_ntsc_rom},
     .banks = BANKS_F4_COUNT,
     .start = banksdemo_start},
    // docs/text.md
    {.name = "Text",
     .rom = {[TV_PAL] = text_rom, [TV_NTSC] = text_ntsc_rom},
     .banks = BANKS_F4_COUNT,
     .sends = true,
     .start = textdemo_start,
     .poll = textdemo_poll},
    // docs/framebuffer.md
    {.name = "The framebuffer",
     .rom = {[TV_PAL] = fb_rom, [TV_NTSC] = fb_ntsc_rom},
     .banks = 1,
     .sends = true,
     .start = fbdemo_start,
     .frame = fbdemo_frame,
     .poll = fbdemo_poll},
    // docs/command-channel.md
    {.name = "The command channel",
     .rom = {[TV_PAL] = command_rom, [TV_NTSC] = command_ntsc_rom},
     .banks = BANKS_F4_COUNT,
     .sends = true,
     .start = commanddemo_start,
     .frame = commanddemo_frame,
     .command = commanddemo_command},
    // docs/games.md: the framebuffer's ROM
    {.name = "Snake",
     .rom = {[TV_PAL] = fb_rom, [TV_NTSC] = fb_ntsc_rom},
     .banks = 1,
     .sends = true,
     .start = snake_start,
     .frame = snake_frame},
    // docs/text.md: its page is where the inputs would be sent from
    {.name = "Text on one page",
     .rom = {[TV_PAL] = textpage_rom, [TV_NTSC] = textpage_ntsc_rom},
     .banks = 1,
     .frame = textpagedemo_frame},
    // docs/text.md: its regions are where the inputs would be sent from
    {.name = "Streamed text",
     .rom = {[TV_PAL] = textstream_rom, [TV_NTSC] = textstream_ntsc_rom},
     .banks = 1,
     .start = textstreamdemo_start,
     .frame = textstreamdemo_frame},
    // docs/bitmap.md: the same regions
    {.name = "The bitmap",
     .rom = {[TV_PAL] = bitmap_rom, [TV_NTSC] = bitmap_ntsc_rom},
     .banks = 1,
     .start = bitmapdemo_start,
     .frame = bitmapdemo_frame},
    // docs/sound.md: the framebuffer's ROM
    {.name = "Sound effects",
     .rom = {[TV_PAL] = fb_rom, [TV_NTSC] = fb_ntsc_rom},
     .banks = 1,
     .sends = true,
     .start = effectdemo_start,
     .frame = effectdemo_frame},
    // docs/samples.md: the framebuffer's ROM, with a sample on every line
    {.name = "Samples",
     .rom = {[TV_PAL] = fbsound_rom, [TV_NTSC] = fbsound_ntsc_rom},
     .banks = 1,
     .sends = true,
     .start = sampledemo_start,
     .frame = sampledemo_frame},
    // docs/input-windows.md: the text's ROM
    {.name = "Input test",
     .rom = {[TV_PAL] = text_rom, [TV_NTSC] = text_ntsc_rom},
     .banks = BANKS_F4_COUNT,
     .sends = true,
     .start = inputtest_start,
     .poll = inputtest_poll},
    // docs/digits.md: the framebuffer's ROM
    {.name = "Digits",
     .rom = {[TV_PAL] = fb_rom, [TV_NTSC] = fb_ntsc_rom},
     .banks = 1,
     .sends = true,
     .start = digitsdemo_start,
     .frame = digitsdemo_frame},
    // docs/settings.md: the text's ROM
    {.name = "Settings",
     .rom = {[TV_PAL] = text_rom, [TV_NTSC] = text_ntsc_rom},
     .banks = BANKS_F4_COUNT,
     .sends = true,
     .start = settingsdemo_start,
     .poll = settingsdemo_poll},
    // docs/leds.md: the text's ROM
    {.name = "The LEDs",
     .rom = {[TV_PAL] = text_rom, [TV_NTSC] = text_ntsc_rom},
     .banks = BANKS_F4_COUNT,
     .sends = true,
     .start = ledsdemo_start,
     .poll = ledsdemo_poll},
    // docs/rp2350.md: the framebuffer's ROM
    {.name = "The time budget",
     .rom = {[TV_PAL] = fb_rom, [TV_NTSC] = fb_ntsc_rom},
     .banks = 1,
     .sends = true,
     .start = budgetdemo_start,
     .frame = budgetdemo_frame},
    // docs/microsd.md: the text's ROM
    {.name = "The microSD card",
     .rom = {[TV_PAL] = text_rom, [TV_NTSC] = text_ntsc_rom},
     .banks = BANKS_F4_COUNT,
     .sends = true,
     .start = carddemo_start,
     .poll = carddemo_poll},
    // docs/radio.md: the text's ROM
    {.name = "The radio",
     .rom = {[TV_PAL] = text_rom, [TV_NTSC] = text_ntsc_rom},
     .banks = BANKS_F4_COUNT,
     .sends = true,
     .start = radiodemo_start,
     .poll = radiodemo_poll},
    // docs/network.md: the text's ROM, and the bitmap's
    {.name = "A text from the network",
     .rom = {[TV_PAL] = text_rom, [TV_NTSC] = text_ntsc_rom},
     .banks = BANKS_F4_COUNT,
     .sends = true,
     .start = nettext_start,
     .poll = nettext_poll},
    {.name = "A picture from the network",
     .rom = {[TV_PAL] = bitmap_rom, [TV_NTSC] = bitmap_ntsc_rom},
     .banks = 1,
     .start = netpicture_start,
     .poll = netpicture_poll},
    // docs/pmod.md: the text's ROM
    {.name = "The expansion pins",
     .rom = {[TV_PAL] = text_rom, [TV_NTSC] = text_ntsc_rom},
     .banks = BANKS_F4_COUNT,
     .sends = true,
     .start = pmoddemo_start,
     .poll = pmoddemo_poll},
};
const uint32_t demosCount = sizeof(demos) / sizeof(demos[0]);

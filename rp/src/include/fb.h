/**
 * File: fb.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The playfield framebuffer: a picture of 40 cells by 113 rows
 * (95 on NTSC), a colour a row, drawn in C and shown by the 2600's playfield,
 * a new one every frame if the app has it, with a sound. Served with
 * fbrom.asm's ROM. The page: docs/framebuffer.md.
 *
 *   if (frame_poll()) {
 *     fb_copy();                       // first: the 6507 is in VBLANK
 *     fbPicture.cells[row][column] = 1;
 *     fb_show();
 *   }
 */

#ifndef FB_H
#define FB_H

#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

#define FB_COLUMNS 40U
#define FB_MAX_ROWS 113U  // PAL's; draw as many as fb_rows() says

// The 2600's channel 0, or 1 beside the samples (sample.h), by its registers'
// names: the kind of sound (0-15), how low it is (0-31) and its volume (0-15,
// 0 is silence). It goes on until another picture changes it.
typedef struct {
  uint8_t audc;
  uint8_t audf;
  uint8_t audv;
} FbSound;

typedef struct {
  uint8_t cells[FB_MAX_ROWS][FB_COLUMNS];  // 0 is black, any other is lit
  uint8_t colours[FB_MAX_ROWS];            // of the row's lit cells
  FbSound sound;                           // from this picture on
} FbPicture;

// The app's to draw in, at any moment. It keeps what was drawn.
extern FbPicture fbPicture;

// Read over SWD.
typedef struct {
  uint32_t shown;      // pictures finished with fb_show()
  uint32_t copied;     // of them, put in the ROM
  uint32_t showMaxUs;  // the longest fb_show()
  uint32_t copyMaxUs;  // the longest fb_copy()
} FbState;
extern volatile FbState vcsromFb;

// Once, with fbrom.asm's ROM served from `rom`: the picture black, and silent.
void fb_start(RomemulEntry* rom, tv_standard_t standard);

// The console's rows: 113 on PAL, 95 on NTSC.
uint32_t fb_rows(void);

// The picture is finished: the next fb_copy() puts it in as it is now. Two
// before a copy: the last one counts.
void fb_show(void);

// First thing when frame_poll() says that a frame has begun, and at no other
// moment: the 6507 is about to read what this writes, and half of the screen
// would be the picture before. With nothing new it does nothing.
void fb_copy(void);

#endif  // FB_H

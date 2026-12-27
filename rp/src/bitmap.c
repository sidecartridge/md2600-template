/**
 * File: bitmap.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: A picture 128 pixels across on the TV (see bitmap.h).
 *
 * Core 0 writes the code of a picture's one or two frames in the set that is
 * not on the TV, and publishes it; core 1 copies it piece by piece (stream.h).
 */

#include "include/bitmap.h"

#include <assert.h>
#include <string.h>

#include "include/bitmap_layout.h"
#include "include/bitmap_ntsc_layout.h"
#include "include/bmpcode.h"
#include "include/markpage.h"
#include "include/setswap.h"
#include "include/stream.h"
#include "include/txtgen.h"
#include "pico/stdlib.h"

#define PIECES 8U
#define PIECE_BYTES 1484U  // the longest is 1,481: test_bitmap.c
#define HALVES 2U
#define PLAYERS 2U  // colours a line
#define COLUMNS 32  // the players' places are the 32 columns' of the text

static_assert(BMPCODE_WIDTH == BITMAP_WIDTH &&
                  BMPCODE_ROW_BYTES == BITMAP_ROW_BYTES &&
                  TXTGEN_LINE_COLOURS == PLAYERS,
              "bitmap.h's shape is not the generator's");
static_assert(BMPSTREAM_ROWS == BITMAP_ROWS_TALL &&
                  BMPSTREAM_NTSC_ROWS < BMPSTREAM_ROWS,
              "bitmap.h's rows are not the ROM's");
static_assert(BMPSTREAM_REGION_B_OFFSET == BMPSTREAM_NTSC_REGION_B_OFFSET &&
                  BMPSTREAM_DONE_ADDR == BMPSTREAM_NTSC_DONE_ADDR &&
                  BMPSTREAM_SEGMENT_ROWS == BMPSTREAM_NTSC_SEGMENT_ROWS &&
                  PIECE_BYTES <= BMPSTREAM_REGION_SIZE,
              "the two standards' ROMs have other regions");
static_assert(BMPSTREAM_SETUP_OFFSET == MARKPAGE_TEXT_SETUP &&
                  BMPSTREAM_NTSC_SETUP_OFFSET == MARKPAGE_TEXT_SETUP &&
                  TXTGEN_SETUP_BYTES == MARKPAGE_TEXT_SETUP_BYTES,
              "the ROM's setup is not where markpage.h has it");

typedef struct {
  uint8_t code[HALVES][PIECES][PIECE_BYTES];
  uint8_t setup[HALVES][TXTGEN_SETUP_BYTES];
  uint32_t bytes[HALVES][PIECES];
  uint32_t halves;  // frames it takes, 1 or 2
  uint32_t background;
} CodeSet;

volatile BitmapStats vcsromBitmap;

static CodeSet __uninitialized_ram(codeSets)[SETSWAP_SETS]
    __attribute__((aligned(4)));
// The picture as the lines of one frame, for the generator.
static uint8_t __uninitialized_ram(
    linePixels)[BITMAP_ROWS_TALL * BITMAP_ROW_BYTES];
static uint8_t __uninitialized_ram(lineColours)[BITMAP_ROWS_TALL * PLAYERS];
static SetSwap swap = SETSWAP_INIT;
static RomemulEntry* served;
static uint32_t lines;  // of the picture, on this standard
static uint32_t half;   // core 1's: which of the picture's frames is next

// stream.h's, in SRAM with all it reads. A picture stays taken for its two
// frames, so both show the same one.
static bool __no_inline_not_in_flash_func(streamBitmap)(uint32_t piece) {
  if (piece == 0U && half == 0U && setswap_take(&swap) == SETSWAP_NONE) {
    return false;
  }
  const CodeSet* from = &codeSets[swap.taken];
  if (piece == 0U) {
    setswap_copy(&served[MARKPAGE_TEXT_SETUP], from->setup[half],
                 TXTGEN_SETUP_BYTES);
    served[MARKPAGE_TEXT_BACKGROUND] = (RomemulEntry)from->background;
  }
  setswap_copy(&served[piece % 2U == 0U ? BMPSTREAM_REGION_A_OFFSET
                                        : BMPSTREAM_REGION_B_OFFSET],
               from->code[half][piece], from->bytes[half][piece]);
  if (piece == PIECES - 1U) {
    vcsromBitmap.frames++;
    half++;
    if (half == from->halves) {
      half = 0;
      setswap_release(&swap);
    }
  }
  return true;
}

// The frame `which` of the picture: a line for each kernel in turn, B's first
// in the second frame.
static void writeFrame(CodeSet* set, const BitmapPicture* picture,
                       uint32_t which) {
  for (uint32_t line = 0; line < lines; line++) {
    const uint32_t row = picture->twoFrames ? line : line / 2U;
    const uint32_t kernel = (which + line) % 2U;
    memcpy(&linePixels[line * BITMAP_ROW_BYTES],
           &picture->pixels[row * BITMAP_ROW_BYTES], BITMAP_ROW_BYTES);
    memcpy(&lineColours[line * PLAYERS],
           &picture->colours[(row * BITMAP_GROUPS) + (kernel * PLAYERS)],
           PLAYERS);
  }
  const BmpcodeFrame frame = {linePixels, (int)lines, which, lineColours,
                              BMPSTREAM_SEGMENT_ROWS};
  for (uint32_t piece = 0; piece < PIECES; piece++) {
    uint16_t next =
        piece % 2U == 0U ? BMPSTREAM_REGION_B_ADDR : BMPSTREAM_REGION_A_ADDR;
    if (piece == PIECES - 1U) next = BMPSTREAM_DONE_ADDR;
    set->bytes[which][piece] = bmpcode_segment(
        set->code[which][piece], PIECE_BYTES, &frame, (int)piece, next, false);
  }
  (void)txtgen_setup(set->setup[which], COLUMNS, which);
}

void bitmap_show(const BitmapPicture* picture) {
  const uint32_t start = time_us_32();
  const uint32_t set = setswap_free(&swap);
  codeSets[set].halves = picture->twoFrames ? HALVES : 1U;
  codeSets[set].background = picture->background;
  for (uint32_t which = 0; which < codeSets[set].halves; which++) {
    writeFrame(&codeSets[set], picture, which);
  }
  setswap_publish(&swap, set);
  const uint32_t took = time_us_32() - start;
  vcsromBitmap.buildUs = took;
  if (took > vcsromBitmap.buildMaxUs) vcsromBitmap.buildMaxUs = took;
  vcsromBitmap.shown++;
}

uint32_t bitmap_rows(tv_standard_t standard, bool twoFrames) {
  const uint32_t rows =
      standard == TV_NTSC ? BMPSTREAM_NTSC_ROWS : BMPSTREAM_ROWS;
  return twoFrames ? rows : rows / 2U;
}

bool bitmap_start(RomemulEntry* rom, tv_standard_t standard) {
  served = rom;
  lines = bitmap_rows(standard, true);
  return stream_start(BMPSTREAM_REGION_B_OFFSET, PIECES, streamBitmap);
}

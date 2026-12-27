// units: rp/src/bitmap.c rp/src/bmpcode.c rp/src/txtgen.c rp/src/fbconv.c
// The bitmap: what each piece of a picture's code is, for each standard and
// width of rows, and how the two cores share a picture that takes two frames.
// The pieces are written here as core 1 writes them.
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "include/bitmap.h"
#include "include/bitmap_layout.h"
#include "include/markpage.h"
#include "include/stream.h"
#include "include/txtgen.h"
#include "test.h"

#define BANK 4096U
#define PIECES 8U
#define LONGEST 1481U

static uint8_t rom[BANK] __attribute__((aligned(4)));
static StreamWrite writePiece;
static uint32_t now;
static uint32_t waited;

bool stream_start(uint32_t regionB, uint32_t pieces, StreamWrite write) {
  writePiece = write;
  return regionB == BMPSTREAM_REGION_B_OFFSET && pieces == PIECES;
}
uint32_t time_us_32(void) { return now; }
void tight_loop_contents(void) {
  waited++;
  now += 1000;
}
void __dmb(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }

static uint8_t pixels[BITMAP_ROWS_TALL * BITMAP_ROW_BYTES];
static uint8_t colours[BITMAP_ROWS_TALL * BITMAP_GROUPS];

// A picture known by one number: its background, and all its colours.
static void show(uint8_t number, bool twoFrames) {
  memset(colours, number, sizeof(colours));
  const BitmapPicture picture = {.pixels = pixels,
                                 .colours = colours,
                                 .background = number,
                                 .twoFrames = twoFrames};
  bitmap_show(&picture);
}

// Where a piece's code ends, its last instruction the jump.
static uint32_t pieceEnd(uint32_t at) {
  uint32_t end = at + BMPSTREAM_REGION_SIZE - 1U;
  while (end > at && rom[end] == 0xEEU) end--;
  for (int i = 0; i < 3 && rom[end - 2U] != 0x4CU; i++) end--;  // whole words
  return end;
}

// One frame of picture `number`: its pieces, each where it goes, its jump and
// its colour, and the players' setup of that `half`.
static uint32_t checkFrame(uint8_t number, uint32_t half) {
  uint32_t longest = 0;
  memset(rom, 0xEE, sizeof(rom));
  for (uint32_t piece = 0; piece < PIECES; piece++) {
    const bool inA = piece % 2U == 0U;
    const uint32_t at =
        inA ? BMPSTREAM_REGION_A_OFFSET : BMPSTREAM_REGION_B_OFFSET;
    memset(rom + at, 0xEE, BMPSTREAM_REGION_SIZE);
    CHECK(writePiece(piece));
    const uint32_t end = pieceEnd(at);
    const uint16_t next = piece == PIECES - 1U ? BMPSTREAM_DONE_ADDR
                          : inA                ? BMPSTREAM_REGION_B_ADDR
                                               : BMPSTREAM_REGION_A_ADDR;
    CHECK_EQ(rom[end - 2U], 0x4C);
    CHECK_EQ(rom[end - 1U] | (rom[end] << 8U), next);
    if (end + 1U - at > longest) longest = end + 1U - at;
    // The first `lda #` loads its row's colour.
    uint32_t load = at;
    while (rom[load] != 0xA9U && load < end) load++;
    CHECK_EQ(rom[load + 1U], number);
  }
  uint8_t setup[TXTGEN_SETUP_BYTES];
  (void)txtgen_setup(setup, 32, half);
  CHECK(memcmp(rom + MARKPAGE_TEXT_SETUP, setup, sizeof(setup)) == 0);
  CHECK_EQ(rom[MARKPAGE_TEXT_BACKGROUND], number);
  return longest;
}

int main(void) {
  // Before the first picture there is nothing to stream.
  CHECK(bitmap_start(rom, TV_PAL));
  CHECK(!writePiece(0));
  CHECK_EQ(bitmap_rows(TV_PAL, false), 96);
  CHECK_EQ(bitmap_rows(TV_PAL, true), 192);
  CHECK_EQ(bitmap_rows(TV_NTSC, false), 95);
  CHECK_EQ(bitmap_rows(TV_NTSC, true), 190);
  uint32_t longest = 0;
  for (tv_standard_t standard = TV_PAL; standard < TV_STANDARDS; standard++) {
    CHECK(bitmap_start(rom, standard));
    // Steady: every frame the first half.
    show(20, false);
    for (int frame = 0; frame < 3; frame++) (void)checkFrame(20, 0);
    // Over two frames: the halves in turn.
    show(21, true);
    for (uint32_t frame = 0; frame < 4; frame++) {
      const uint32_t length = checkFrame(21, frame % 2U);
      if (length > longest) longest = length;
    }
    // Another picture after the first half: the second is still the old one's.
    (void)checkFrame(21, 0);
    show(22, true);
    CHECK_EQ(waited, 0);
    (void)checkFrame(21, 1);
    (void)checkFrame(22, 0);
    // Steady from here: after the second half, never in its place.
    show(23, false);
    CHECK_EQ(waited, 0);
    (void)checkFrame(22, 1);
    (void)checkFrame(23, 0);
    (void)checkFrame(23, 0);
  }
  // Its room in the set, and no less: bitmap.c's PIECE_BYTES.
  CHECK_EQ(longest, LONGEST);
  // Two more while one is on the TV: it waits, but not for ever.
  CHECK(writePiece(0));
  show(24, false);
  CHECK_EQ(waited, 0);
  show(25, false);
  CHECK(waited > 20 && waited <= 50);
  // The longest stays when a shorter one follows.
  const uint32_t longestUs = vcsromBitmap.buildMaxUs;
  CHECK(longestUs >= 20000U);
  CHECK(writePiece(0));
  show(26, false);
  CHECK(vcsromBitmap.buildUs < longestUs);
  CHECK_EQ(vcsromBitmap.buildMaxUs, longestUs);
  // A pixel: the leftmost is bit 7.
  bitmap_set(pixels, 0, 0);
  bitmap_set(pixels, 127, 191);
  CHECK_EQ(pixels[0], 0x80);
  CHECK_EQ(pixels[sizeof(pixels) - 1U], 0x01);
  TEST_END();
}

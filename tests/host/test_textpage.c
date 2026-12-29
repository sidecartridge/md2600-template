// units: rp/src/textpage.c rp/src/txtgen.c rp/src/fbconv.c
// The text on one page: what textpage_write() writes in the served ROM, and
// where, for odd input. That the page is the right one is txtgen_test.py's.
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "include/markpage.h"
#include "include/textpage.h"
#include "include/txt_layout.h"
#include "test.h"

#define ROM_BYTES 4096U
#define UNTOUCHED 0xA5

static uint8_t rom[ROM_BYTES];
static uint32_t now;

uint32_t time_us_32(void) { return now += 100U; }

// A page of one line five times, in a ROM filled first.
static bool write(const char* line, int columns, uint8_t background) {
  TextPage page = {
      .colour = 0x0E, .background = background, .columns = columns};
  for (int i = 0; i < TEXTPAGE_LINES; i++) page.lines[i] = line;
  memset(rom, UNTOUCHED, sizeof(rom));
  return textpage_write(rom, &page);
}

// Two frames of a text: 32 columns take both.
static void framesOf(const char* line, int columns, uint8_t* out) {
  for (uint32_t frame = 0; frame < 2; frame++) {
    CHECK(write(line, columns, 0x20));
    memcpy(out + (frame * ROM_BYTES), rom, ROM_BYTES);
  }
}

static void checkInput(int columns) {
  static uint8_t empty[2 * ROM_BYTES];
  static uint8_t other[2 * ROM_BYTES];
  char tooLong[200];
  char full[33] = "";
  memset(tooLong, 'x', sizeof(tooLong) - 1);
  tooLong[sizeof(tooLong) - 1] = '\0';
  memset(full, 'x', (size_t)columns);
  framesOf("", columns, empty);
  framesOf(NULL, columns, other);
  CHECK(memcmp(empty, other, sizeof(empty)) == 0);
  framesOf("\t\n\x80\xff", columns, other);  // not in the font: spaces
  CHECK(memcmp(empty, other, sizeof(empty)) == 0);
  framesOf(full, columns, empty);
  framesOf(tooLong, columns, other);
  CHECK(memcmp(empty, other, sizeof(empty)) == 0);
  // 32 columns draw the other half in the next frame; 12, the same again.
  CHECK((memcmp(empty, empty + ROM_BYTES, ROM_BYTES) != 0) == (columns == 32));
}

// The program's own code, the frame mark and the go word stay as they were.
static void checkPlaces(void) {
  for (int columns = 12; columns <= 32; columns += 20) {
    CHECK(write("Everything", columns, 0x42));
    CHECK_EQ(rom[MARKPAGE_TEXT_BACKGROUND], 0x42);
    for (uint32_t at = TXT_CODE_END_OFFSET; at < ROM_BYTES; at++) {
      const bool setup =
          at >= TXT_SETUP_OFFSET && at < TXT_SETUP_OFFSET + TXT_SETUP_BYTES;
      if (at == MARKPAGE_TEXT_BACKGROUND) continue;
      CHECK((rom[at] == UNTOUCHED) != setup);
    }
  }
}

// The page's first instruction is `lda #colour`.
static void checkColour(void) {
  for (int colour = 0x0E; colour <= 0x4E; colour += 0x40) {
    const TextPage page = {.colour = (uint8_t)colour, .columns = 32};
    CHECK(textpage_write(rom, &page));
    CHECK_EQ(rom[TXT_CODE_OFFSET + 1U], colour);
  }
}

static void checkRefused(void) {
  const uint32_t before = vcsromTextPage.written;
  CHECK(!write("Hello", 24, 0x42));
  CHECK_EQ(vcsromTextPage.refused, 1);
  CHECK_EQ(vcsromTextPage.written, before);
  for (uint32_t at = 0; at < ROM_BYTES; at++) CHECK_EQ(rom[at], UNTOUCHED);
}

int main(void) {
  checkInput(12);
  checkInput(32);
  checkPlaces();
  checkColour();
  checkRefused();
  CHECK_EQ(vcsromTextPage.writeUs, 100);
  CHECK_EQ(vcsromTextPage.writeMaxUs, 100);
  TEST_END();
}

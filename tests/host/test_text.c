// units: rp/src/text.c rp/src/txtgen.c rp/src/fbconv.c
// defines: -DVCSROM_PAGEWORK=1
// The banked text: what text_show() writes for odd input, and how the two
// cores share the two sets of pages. The page work is called here as core 1
// calls it. Each barrier in text.c is a place where the test may act as the
// other core: the moments that matter are tried every time, not by luck.
#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "include/banks.h"
#include "include/markpage.h"
#include "include/text.h"
#include "include/text_layout.h"
#include "test.h"

#define BANK 4096U
#define PAGES 6U

static uint8_t rom[8 * BANK] __attribute__((aligned(4)));
static uint8_t image[8 * BANK];
static BanksPageWork work;
static void (*atBarrier)(void);
static bool mayWait;
static int waited;
static jmp_buf away;

const BankScheme banksF4;
void banks_setPageWork(BanksPageWork wanted) { work = wanted; }
bool banks_start(const void* banks, const BankScheme* scheme) {
  return banks == rom && scheme == &banksF4;
}
uint32_t time_us_32(void) { return 0; }

void __dmb(void) {
  __atomic_thread_fence(__ATOMIC_SEQ_CST);
  void (*act)(void) = atBarrier;
  atBarrier = NULL;
  if (act) act();
}

// text_show() waits for core 1, which is stopped here: leave it, or fail.
void tight_loop_contents(void) {
  waited++;
  if (mayWait) longjmp(away, 1);
  fprintf(stderr, "text_show() waits for a set nobody copies\n");
  exit(1);
}

// A screen known by one number: its colours and its background.
static bool show(uint8_t number) {
  TextScreen screen = {.columns = 32, .background = number};
  memset(screen.colours, number, sizeof(screen.colours));
  return text_show(&screen);
}

// The screen in the banks, or -1 when they hold parts of two.
static int inBanks(void) {
  const uint8_t number = rom[MARKPAGE_TEXT_BACKGROUND];
  for (uint32_t k = 1; k <= PAGES; k++) {
    if (rom[(k * BANK) + 1U] != number) return -1;  // the page's `lda #colour`
  }
  return number;
}

// What core 1 puts in the banks for a screen, both frames.
static void pagesOf(const char* line, int columns, uint8_t* out) {
  TextScreen screen = {.columns = columns};
  for (int i = 0; i < TEXT_LINES; i++) screen.lines[i] = line;
  CHECK(text_show(&screen));
  for (uint32_t frame = 0; frame < 2; frame++) {
    memset(rom + BANK, 0, PAGES * BANK);
    work();
    memcpy(out + (frame * PAGES * BANK), rom + BANK, PAGES * BANK);
  }
}

static void checkInput(void) {
  static uint8_t empty[2 * PAGES * BANK];
  static uint8_t other[2 * PAGES * BANK];
  char tooLong[200];
  memset(tooLong, 'x', sizeof(tooLong) - 1);
  tooLong[sizeof(tooLong) - 1] = '\0';
  for (int columns = 12; columns <= 32; columns += 20) {
    char full[33] = "";
    memset(full, 'x', (size_t)columns);
    pagesOf("", columns, empty);
    pagesOf(NULL, columns, other);
    CHECK(memcmp(empty, other, sizeof(empty)) == 0);
    pagesOf("\t\n\x80\xff", columns, other);  // not in the font: spaces
    CHECK(memcmp(empty, other, sizeof(empty)) == 0);
    pagesOf(full, columns, empty);
    pagesOf(tooLong, columns, other);
    CHECK(memcmp(empty, other, sizeof(empty)) == 0);
  }
  // A width there is not: refused, and the TV keeps what it had.
  CHECK(show(7));
  const uint32_t shown = vcsromText.shown;
  const TextScreen wrong = {.columns = 24, .background = 9};
  CHECK(!text_show(&wrong));
  CHECK_EQ(vcsromText.refused, 1);
  CHECK_EQ(vcsromText.shown, shown);
  work();
  CHECK_EQ(inBanks(), 7);
}

// Core 0, while core 1 has said which set it copies and stands still.
static void showOne(void) { CHECK(show(21)); }
static void showTwo(void) {
  CHECK(show(31));  // the other set: at once
  CHECK_EQ(waited, 0);
  mayWait = true;
  if (setjmp(away) == 0) {
    (void)show(32);  // the set being copied: it must wait
    CHECK(false);
  }
  mayWait = false;
}

static void checkCores(void) {
  CHECK(show(20));
  // Another screen between core 1's word and its second look: the new one.
  atBarrier = showOne;
  work();
  CHECK_EQ(inBanks(), 21);
  CHECK_EQ(waited, 0);
  // Two of them: the second never writes the set core 1 is about to copy.
  atBarrier = showTwo;
  work();
  CHECK_EQ(waited, 1);
  CHECK_EQ(inBanks(), 31);
  // Core 1 done: nothing to wait for.
  CHECK(show(33));
  CHECK(show(34));
  CHECK_EQ(waited, 1);
  work();
  CHECK_EQ(inBanks(), 34);
}

int main(void) {
  memset(image, 0xA5, sizeof(image));
  CHECK(text_start(rom, image));
  CHECK_EQ(rom[0], 0);  // bank 0 was served before
  CHECK(memcmp(rom + BANK, image + BANK, sizeof(image) - BANK) == 0);
  // Before the first screen core 1 leaves the banks alone.
  work();
  CHECK_EQ(vcsromText.copies, 0);
  CHECK(memcmp(rom + BANK, image + BANK, sizeof(image) - BANK) == 0);
  checkInput();
  checkCores();
  TEST_END();
}

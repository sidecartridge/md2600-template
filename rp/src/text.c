/**
 * File: text.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Twelve lines of text on the TV (see text.h).
 *
 * Core 0 writes the pages of a screen, 6507 code, into the set that is not on
 * the TV, and publishes it. Core 1 copies the published set into the banks
 * once a frame, while the 6507 is in bank 0. So the slow part, the writing, is
 * never under the 6507, and nothing core 0 does later stops the copies.
 */

#include "include/text.h"

#include <assert.h>
#include <string.h>

#include "hardware/sync.h"
#include "include/banks.h"
#include "include/markpage.h"
#include "include/text_layout.h"
#include "include/txtgen.h"
#include "pico/stdlib.h"

// 32 columns take two frames, each with half of every letter.
#define VARIANTS 2U
#define PAGE_BYTES (TXT_CODE_END_OFFSET - TXT_CODE_OFFSET)
#define PAGE_LINES 2
#define WORD 4U
#define SETS 2U
#define NO_SET UINT32_MAX

static_assert(TXT_LINES == TEXT_LINES && TXT_PAGE_BANKS == TEXT_COLOURS &&
                  TEXT_COLOURS * PAGE_LINES == TEXT_LINES,
              "text.h's shape is not the ROM's");
static_assert(TXT_SETUP_OFFSET == MARKPAGE_TEXT_SETUP &&
                  TXT_SETUP_BYTES == MARKPAGE_TEXT_SETUP_BYTES,
              "the ROM's setup is not where markpage.h has it");

typedef struct {
  uint8_t pages[VARIANTS][TXT_PAGE_BANKS][PAGE_BYTES];
  uint8_t setup[VARIANTS][TXT_SETUP_BYTES];
  uint32_t bytes[TXT_PAGE_BANKS];
  uint32_t background;
} PageSet;

volatile TextStats vcsromText;

static PageSet __uninitialized_ram(sets)[SETS] __attribute__((aligned(WORD)));
static RomemulEntry* served;
// The set to show, core 0's word; and the one being copied, core 1's.
static volatile uint32_t published = NO_SET;
static volatile uint32_t copying = NO_SET;

static __force_inline void copyWords(volatile uint32_t* dest,
                                     const volatile uint32_t* from,
                                     uint32_t bytes) {
  for (uint32_t i = 0; i < (bytes + WORD - 1U) / WORD; i++) dest[i] = from[i];
}

// The page work: core 1 runs it at the end of each picture. In SRAM with all
// it reads.
static void __no_inline_not_in_flash_func(copyPages)(void) {
  // Say which set, then look again: core 0 may have published the other one
  // meanwhile, and be writing this.
  uint32_t set = NO_SET;
  do {
    set = published;
    if (set == NO_SET) return;
    copying = set;
    __dmb();
  } while (published != set);

  const PageSet* from = &sets[set];
  const uint32_t variant = vcsromText.copies % VARIANTS;
  for (uint32_t k = 0; k < TXT_PAGE_BANKS; k++) {
    copyWords((volatile uint32_t*)&served[((k + 1U) * ROMEMUL_ROM_SIZE) +
                                          TXT_CODE_OFFSET],
              (const volatile uint32_t*)from->pages[variant][k],
              from->bytes[k]);
  }
  copyWords((volatile uint32_t*)&served[TXT_SETUP_OFFSET],
            (const volatile uint32_t*)from->setup[variant], TXT_SETUP_BYTES);
  served[MARKPAGE_TEXT_BACKGROUND] = (RomemulEntry)from->background;
  vcsromText.copies++;
  __dmb();
  copying = NO_SET;
}

// A page is two lines, and ends with a jump to the next bank's.
static bool writeSet(PageSet* set, const TextScreen* screen) {
  const char* lines[TEXT_LINES];
  for (int i = 0; i < TEXT_LINES; i++) {
    lines[i] = screen->lines[i] != NULL ? screen->lines[i] : "";
  }
  for (unsigned variant = 0; variant < VARIANTS; variant++) {
    for (int k = 0; k < TXT_PAGE_BANKS; k++) {
      const int next = (k + 2) % (TXT_PAGE_BANKS + 1);  // after the last, 0
      const TxtgenShape shape = {
          .columns = screen->columns,
          .parity = variant,
          .colour = screen->colours[k],
          .gapLines = TXT_GAP_LINES,
          .scanlines = PAGE_LINES * TXT_LINE_SCANLINES,
          .doneAddr = (uint16_t)(TXT_TRAMP_BASE + (TXT_TRAMP_SIZE * next))};
      set->bytes[k] =
          txtgen_page(set->pages[variant][k], PAGE_BYTES,
                      lines + (ptrdiff_t)(k * PAGE_LINES), PAGE_LINES, &shape);
      if (set->bytes[k] == 0) return false;
    }
    (void)txtgen_setup(set->setup[variant], screen->columns, variant);
  }
  set->background = screen->background;
  return true;
}

bool text_show(const TextScreen* screen) {
  const uint32_t start = time_us_32();
  const uint32_t set = published == 0U ? 1U : 0U;
  // At most the copy of a frame, when the last screen was shown just now.
  while (copying == set) tight_loop_contents();
  if (!writeSet(&sets[set], screen)) {
    vcsromText.refused++;
    return false;
  }
  __dmb();
  published = set;
  __dmb();
  const uint32_t took = time_us_32() - start;
  vcsromText.buildUs = took;
  if (took > vcsromText.buildMaxUs) vcsromText.buildMaxUs = took;
  vcsromText.shown++;
  return true;
}

bool text_start(RomemulEntry* rom, const uint8_t* image) {
  memcpy(rom + ROMEMUL_ROM_SIZE, image + ROMEMUL_ROM_SIZE,
         (BANKS_F4_COUNT - 1U) * ROMEMUL_ROM_SIZE);
  served = rom;
  banks_setPageWork(copyPages);
  return banks_start(rom, &banksF4);
}

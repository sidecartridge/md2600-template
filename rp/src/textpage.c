/**
 * File: textpage.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Five lines of text on one page (see textpage.h). The 6507 is in
 * VBLANK, in its own code at $FF00, while the board writes the page it runs
 * next.
 */

#include "include/textpage.h"

#include <assert.h>

#include "include/markpage.h"
#include "include/txt_layout.h"
#include "include/txtgen.h"
#include "pico/stdlib.h"

#define PAGE_BYTES (TXT_CODE_END_OFFSET - TXT_CODE_OFFSET)

static_assert(TXT_LINES == TEXTPAGE_LINES,
              "textpage.h's lines are not the ROM's");
static_assert(TXT_SETUP_OFFSET == MARKPAGE_TEXT_SETUP &&
                  TXT_SETUP_BYTES == MARKPAGE_TEXT_SETUP_BYTES,
              "the ROM's setup is not where markpage.h has it");

volatile TextPageStats vcsromTextPage;

bool textpage_write(RomemulEntry* rom, const TextPage* page) {
  const uint32_t start = time_us_32();
  static unsigned variant = 0;  // which half of the letters: 32 columns
  const char* lines[TEXTPAGE_LINES];
  for (int i = 0; i < TEXTPAGE_LINES; i++) {
    lines[i] = page->lines[i] != NULL ? page->lines[i] : "";
  }
  const TxtgenShape shape = {.columns = page->columns,
                             .parity = variant,
                             .colour = page->colour,
                             .gapLines = TXT_GAP_LINES,
                             .scanlines = TXT_SCANLINES,
                             .doneAddr = TXT_DONE_ADDR};
  // A width there is not: nothing is written. Any text fits.
  if (txtgen_page(rom + TXT_CODE_OFFSET, PAGE_BYTES, lines, TEXTPAGE_LINES,
                  &shape) == 0) {
    vcsromTextPage.refused++;
    return false;
  }
  (void)txtgen_setup(rom + TXT_SETUP_OFFSET, page->columns, variant);
  rom[MARKPAGE_TEXT_BACKGROUND] = page->background;
  variant ^= 1U;
  const uint32_t took = time_us_32() - start;
  vcsromTextPage.writeUs = took;
  if (took > vcsromTextPage.writeMaxUs) vcsromTextPage.writeMaxUs = took;
  vcsromTextPage.written++;
  return true;
}

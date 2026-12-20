/**
 * File: keptword.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The word an app keeps across its own reboot (keptword.h).
 */

#include "include/keptword.h"

void keptword_set(volatile KeptWord* word, uint32_t choice) {
  word->choice = choice;
  word->mark = KEPTWORD_MARK;
}

uint32_t keptword_take(volatile KeptWord* word, uint32_t count,
                       uint32_t dflt) {
  const uint32_t choice =
      (word->mark == KEPTWORD_MARK && word->choice < count) ? word->choice
                                                            : dflt;
  keptword_clear(word);
  return choice;
}

void keptword_clear(volatile KeptWord* word) {
  word->mark = 0;
  word->choice = 0;
}

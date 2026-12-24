/**
 * File: keptword.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The word an app keeps across its own reboot (keptword.h).
 */

#include "include/keptword.h"

#include <stdbool.h>

void keptword_set(volatile KeptWord* word, uint32_t choice, uint32_t from) {
  word->choice = choice;
  word->from = from;
  word->mark = KEPTWORD_MARK;
}

uint32_t keptword_take(volatile KeptWord* word, uint32_t count,
                       uint32_t dflt, uint32_t* from) {
  const bool marked = word->mark == KEPTWORD_MARK;
  const uint32_t choice =
      (marked && word->choice < count) ? word->choice : dflt;
  *from = (marked && word->from < count) ? word->from : dflt;
  keptword_clear(word);
  return choice;
}

void keptword_clear(volatile KeptWord* word) {
  word->mark = 0;
  word->choice = 0;
  word->from = 0;
}

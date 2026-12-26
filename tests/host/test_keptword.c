// units: rp/src/keptword.c
#include "include/keptword.h"
#include "test.h"

int main(void) {
  KeptWord word;
  uint32_t from = 9;

  // A power-on leaves noise: no mark, the default.
  word.mark = 0x12345678U;
  word.choice = 1;
  word.from = 1;
  CHECK_EQ(keptword_take(&word, 2, 0, &from), 0);
  CHECK_EQ(from, 0);

  // Set, then taken once: the choice, then the default.
  keptword_set(&word, 1, 1);
  CHECK_EQ(keptword_take(&word, 2, 0, &from), 1);
  CHECK_EQ(from, 1);
  CHECK_EQ(word.mark, 0);
  CHECK_EQ(keptword_take(&word, 2, 0, &from), 0);
  CHECK_EQ(from, 0);

  // A choice out of range: the default, and cleared.
  keptword_set(&word, 5, 5);
  CHECK_EQ(keptword_take(&word, 2, 0, &from), 0);
  CHECK_EQ(from, 0);
  CHECK_EQ(word.mark, 0);

  // Cleared after a reboot that did not happen: the default.
  keptword_set(&word, 1, 1);
  keptword_clear(&word);
  CHECK_EQ(keptword_take(&word, 2, 0, &from), 0);

  // The noise can hold the mark with a wild choice: still in range or not.
  word.mark = KEPTWORD_MARK;
  word.choice = 0xFFFFFFFFU;
  CHECK_EQ(keptword_take(&word, 2, 1, &from), 1);

  TEST_END();
}

/**
 * File: keptword.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The word an app keeps across its own reboot: which of its
 * programs to serve at the next start. It lives in SRAM that crt0 does not
 * zero (__uninitialized_ram), which a watchdog reboot keeps; a power-on
 * leaves noise there, so it carries a mark. Set it just before the reboot;
 * take it after the power-on check and before serving. Taking clears it: a
 * later start that nobody asked for comes up with the default.
 */

#ifndef KEPTWORD_H
#define KEPTWORD_H

#include <stdint.h>

#define KEPTWORD_MARK 0x4B455054U  // "KEPT"

typedef struct {
  uint32_t mark;    // KEPTWORD_MARK when set
  uint32_t choice;  // the program to serve
  uint32_t from;    // the one that was served
} KeptWord;

// Keep `choice` for the next start, and `from`, the program left for it.
void keptword_set(volatile KeptWord* word, uint32_t choice, uint32_t from);

// The choice kept, if it is marked and below `count`; otherwise `dflt`.
// The program left into `from`, by the same rule. Clears the word either way.
uint32_t keptword_take(volatile KeptWord* word, uint32_t count, uint32_t dflt,
                       uint32_t* from);

// Forget a choice set for a reboot that did not happen.
void keptword_clear(volatile KeptWord* word);

#endif  // KEPTWORD_H

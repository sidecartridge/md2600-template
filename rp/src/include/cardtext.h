/**
 * File: cardtext.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: A page of a text file as lines of the TV's text: cut at
 * the width, whatever the file has in it. No SDK and no card: tested on the
 * host.
 */

#ifndef CARDTEXT_H
#define CARDTEXT_H

#include <stdbool.h>
#include <stddef.h>

#define CARDTEXT_COLUMNS 32
#define CARDTEXT_LINES 10
// What a page takes of a file at most, when every line is full and ends in CR
// and LF: read as much as this at the page's start.
#define CARDTEXT_PAGE_BYTES ((size_t)CARDTEXT_LINES * (CARDTEXT_COLUMNS + 2))

typedef char CardLine[CARDTEXT_COLUMNS + 1];

// Fill `lines` with the page that starts at `bytes`, the ones left over empty;
// how many bytes it took, which is where the next page starts. A longer line
// goes on in the next one; a tab is a space, and what is not ASCII a '?'.
size_t cardtext_page(const char* bytes, size_t length,
                     CardLine lines[CARDTEXT_LINES]);

// `name` in `line` from `column` on, its end left out when it does not fit,
// with a '/' after a folder's.
void cardtext_name(CardLine line, int column, const char* name, bool folder);

#endif  // CARDTEXT_H

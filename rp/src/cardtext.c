/**
 * File: cardtext.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: Text files and names for the TV (see cardtext.h).
 */

#include "include/cardtext.h"

#include <string.h>

#define FIRST_PRINTABLE ' '
#define LAST_PRINTABLE '~'

static char printable(char byte) {
  if (byte == '\t') return ' ';
  return byte >= FIRST_PRINTABLE && byte <= LAST_PRINTABLE ? byte : '?';
}

size_t cardtext_page(const char* bytes, size_t length,
                     CardLine lines[CARDTEXT_LINES]) {
  size_t taken = 0;
  memset(lines, 0, sizeof(CardLine) * CARDTEXT_LINES);
  for (int line = 0; line < CARDTEXT_LINES; line++) {
    int column = 0;
    while (taken < length && bytes[taken] != '\n' && bytes[taken] != '\r' &&
           column < CARDTEXT_COLUMNS) {
      lines[line][column++] = printable(bytes[taken++]);
    }
    // The line's end: CR, LF or the two, also right after a full line.
    if (taken < length && bytes[taken] == '\r') taken++;
    if (taken < length && bytes[taken] == '\n') taken++;
  }
  return taken;
}

void cardtext_name(CardLine line, int column, const char* name, bool folder) {
  while (*name != '\0' && column < CARDTEXT_COLUMNS) {
    line[column++] = printable(*name++);
  }
  if (folder) {
    line[column < CARDTEXT_COLUMNS ? column++ : CARDTEXT_COLUMNS - 1] = '/';
  }
  line[column] = '\0';
}

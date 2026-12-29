// units: rp/src/cardtext.c
// A text file's pages and the names of a card, as lines of the TV's text.
#include "include/cardtext.h"

#include <string.h>

#include "test.h"

#define LINE "ABCDEFGHIJKLMNOPQRSTUVWXYZ012345"  // 32

static CardLine lines[CARDTEXT_LINES];

static size_t page(const char* text) {
  return cardtext_page(text, strlen(text), lines);
}

int main(void) {
  // The three ends of a line, an empty line, and no end at the file's.
  memset(lines, 'x', sizeof(lines));
  CHECK_EQ(page("one\r\ntwo\n\rfour\n\nsix"), 19);
  CHECK(strcmp(lines[0], "one") == 0 && strcmp(lines[1], "two") == 0);
  CHECK(lines[2][0] == '\0' && strcmp(lines[3], "four") == 0);
  CHECK(lines[4][0] == '\0' && strcmp(lines[5], "six") == 0);
  for (int i = 6; i < CARDTEXT_LINES; i++) CHECK_EQ(lines[i][0], '\0');

  // A full line's own end makes no empty line; a longer one goes on.
  CHECK_EQ(page(LINE "\r\nnext"), 38);
  CHECK(strcmp(lines[0], LINE) == 0 && strcmp(lines[1], "next") == 0);
  CHECK_EQ(page(LINE "more"), 36);
  CHECK(strcmp(lines[0], LINE) == 0 && strcmp(lines[1], "more") == 0);

  // What the TV has no letter for.
  CHECK_EQ(cardtext_page("a\tb\0c\x80\x7F~", 8, lines), 8);
  CHECK(strcmp(lines[0], "a b?c??~") == 0);

  // Page after page takes the whole file, each byte once, and never needs more
  // than CARDTEXT_PAGE_BYTES.
  static char file[(CARDTEXT_PAGE_BYTES * 3) + 1];
  for (size_t i = 0; i < CARDTEXT_LINES * 3U; i++) {
    memcpy(file + (i * 34U), LINE "\r\n", 34);
  }
  size_t at = 0;
  for (int i = 0; i < 3; i++) {
    const size_t took = cardtext_page(file + at, CARDTEXT_PAGE_BYTES, lines);
    CHECK_EQ(took, CARDTEXT_PAGE_BYTES);
    for (int j = 0; j < CARDTEXT_LINES; j++) CHECK(strcmp(lines[j], LINE) == 0);
    at += took;
  }
  CHECK_EQ(at, strlen(file));
  CHECK_EQ(cardtext_page(file, 0, lines), 0);
  CHECK_EQ(lines[0][0], '\0');

  // Names, short, just as long as the line, and longer.
  CardLine line = "> ";
  cardtext_name(line, 2, "GAMES", true);
  CHECK(strcmp(line, "> GAMES/") == 0);
  cardtext_name(line, 2, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123", false);
  CHECK(strcmp(line, "> ABCDEFGHIJKLMNOPQRSTUVWXYZ0123") == 0);
  cardtext_name(line, 2, "ABCDEFGHIJKLMNOPQRSTUVWXYZ012345", true);
  CHECK(strcmp(line, "> ABCDEFGHIJKLMNOPQRSTUVWXYZ012/") == 0);
  cardtext_name(line, 0, "", false);
  CHECK_EQ(line[0], '\0');
  TEST_END();
}

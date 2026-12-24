/**
 * File: txtgen.h
 * Author: Diego Parrilla Santamaría
 * Date: November 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The text ROM's page generator: 6507 code that draws text, 32
 * columns the way the PlusCart menu does or 12 with no flicker (see
 * txtgen.c), and the setup block that sets the players up for it. Plain C,
 * no SDK: tools/dev/txtgen_test.py compiles it on the host and checks it
 * against target/atari2600/txttool.py.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/include/txtgen.h at commit fb74bc6, unchanged.
 */

#ifndef TXTGEN_H
#define TXTGEN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TXTGEN_COLUMNS_MAX 32
#define TXTGEN_SETUP_BYTES 8
#define TXTGEN_PAGE_BASE 0xF000U  // where every page runs from
#define TXTGEN_QR_LINES_MAX 8     // scanlines a module at most: square
#define TXTGEN_QR_QUIET_HALVES 3  // the quiet zone sought: 1.5 modules a side
#define TXTGEN_QR_QUIET_MODULES_MAX 4

typedef struct {
  int columns;        // the kernel: 32 or 12
  unsigned parity;    // the frame variant, 0 even or 1 odd (32 columns only)
  uint8_t colour;     // the text's colour
  int gapLines;       // empty scanlines after each text line
  int scanlines;      // the page's scanlines, padded up to this
  uint16_t doneAddr;  // where the page jumps back to in the ROM
} TxtgenShape;

// Writes the page for `lineCount` lines of text (each up to `columns`
// characters, padded with spaces) into `out`, and returns its size, or 0
// when it does not fit in `capacity` or `shape->scanlines`, or the kernel
// is unknown.
size_t txtgen_page(uint8_t* out, size_t capacity, const char* const* lines,
                   int lineCount, const TxtgenShape* shape);

// The QR screen: text lines (32 or 12 columns) above and below a QR code
// drawn with the playfield (one pixel a module across, centred; light
// modules and the quiet zone lit in codeColour on the black background).
typedef struct {
  const char* const* above;  // text lines above the code (12 columns)
  int aboveCount;
  const char* const* below;  // and below it
  int belowCount;
  const uint8_t* modules;  // size x size, row by row: 1 dark
  int size;
  int columns;      // the text's kernel: 32 or 12
  unsigned parity;  // the frame variant (32 columns only)
  uint8_t textColour;
  uint8_t codeColour;
  int gapLines;       // empty scanlines after each text line
  int scanlines;      // the page's scanlines, padded up to this
  uint16_t doneAddr;  // where the page jumps back to in the ROM
} TxtgenQr;

// Where the page's parts fall, in scanlines from its first.
typedef struct {
  int linesPerModule;  // scanlines a module row
  int quietLines;      // lit scanlines above the code, and below it
  int textTop;         // the first text line above
  int codeTop;         // the code's first row
  int belowTop;        // the first text line below
  int used;            // scanlines before the padding
} TxtgenQrLayout;

// The layout for `screen` (at least one text line above and one below): as many
// scanlines a module as leave 1.5 modules of quiet zone above and below, up to
// TXTGEN_QR_LINES_MAX. False when it does not fit.
bool txtgen_qrLayout(const TxtgenQr* screen, TxtgenQrLayout* layout);

// Writes the QR screen's page into `out` (run from TXTGEN_PAGE_BASE), fills
// `layout`, and returns its size, or 0 when it does not fit or the kernel is
// unknown. The players are set up as for the text's kernel and frame
// variant (txtgen_setup).
size_t txtgen_qrPage(uint8_t* out, size_t capacity, const TxtgenQr* screen,
                     TxtgenQrLayout* layout);

#if defined(TXTGEN_QR_BANKS) && (TXTGEN_QR_BANKS != 0)
// With TXTGEN_QR_BANKS defined, not 0, for txtgen.c and its callers: a
// build that does not ask for it compiles to the code it had before.
//
// The pages of a banked ROM, one a bank, for a screen that does not fit one.
typedef struct {
  uint8_t* first;      // the first page's bytes (run from TXTGEN_PAGE_BASE)
  size_t stride;       // from a page's first byte to the next page's: a bank
  size_t capacity;     // a page's area
  int maxPages;        // the pages there are
  uint16_t nextAddr;   // page k (0 on) ends with a jump to nextAddr + k *
  uint16_t nextStep;   //   nextStep, which must lead to page k + 1
  uint16_t lastAddr;   // but the last page with a jump here: back to the ROM
  uint8_t backColour;  // the text bands' background colour, 0 for none
} TxtgenBanks;

// Writes the QR screen as pages of a banked ROM, fills `layout`, and returns
// the pages it wrote, or 0 when it cannot: an unknown kernel, a screen that
// does not fit its scanlines, no gap scanline after a text line
// (`gapLines` 0), a part too big for a page, or more pages than `maxPages`.
// `sizes[k]`, when not NULL, gets page k's bytes; `screen->doneAddr` is not
// used. The screen is cut only where the hop to the next bank (10 cycles)
// has room: between two text lines, as the text pages are; after the text
// above, whose last line gives its last gap scanline to the code's page;
// and after the code, once the playfield is cleared. The text above starts
// with the playfield's setup, the code is a page of its own, and a page of
// text holds as many lines as fit.
//
// With `banks->backColour` not 0 the text bands above and below the code
// have that background colour, and the border mask of the text ROMs: 12
// pixels of black at both edges, which hide the 8 pixels the 32-column
// kernel's HMOVE blanks at the left of every other scanline. The code's
// scanlines keep a black background (its dark modules) under a playfield
// lit from edge to edge. The pages set and change that state themselves:
// the first page at its start, the code's page on the quiet zone's first
// scanline and on the scanline after its last; the hop after the code then
// lands at cycle 38. The pages leave the bands' state behind: PF0 the mask,
// the playfield reflected, COLUPF black, COLUBK the colour. With 0 the
// pages are the same bytes as before the field existed, and none stores
// COLUBK: after a screen with a colour, the program's own COLUBK must be
// black for one with none, or its dark modules take the colour left. The
// scanlines before the first page are the program's too: give its COLUBK
// and `backColour` the same value.
int txtgen_qrBankPages(const TxtgenBanks* banks, const TxtgenQr* screen,
                       TxtgenQrLayout* layout, size_t* sizes);
#endif

// One scanline of the 32-column kernel A or B as a bitmap's (bmpcode.c):
// its prefix, which sets COLUP0 and COLUP1 to `colours` in the horizontal
// blank (`lda #` / `sta` twice, 10 cycles: in A after `sleepA` - 10 cycles
// of NOPs, `sleepA` 13 after the previous scanline's kernel, 14 straight
// after a WSYNC, 10 after a 3-cycle jmp; in B in place of its NOPs, after
// its HMOVE and RESP0), and the kernel with `immediates` stored as given,
// in the patch order (txtgen_column32), not shifted. Returns its size, or
// 0 when it does not fit in `capacity`.
#define TXTGEN_IMMEDIATES 8
#define TXTGEN_LINE_COLOURS 2  // COLUP0, COLUP1
#define TXTGEN_COLOUR_CYCLES 10
#define TXTGEN_LINE32_MAX 60  // B: its 12-byte prefix and 48 bytes
size_t txtgen_line32(uint8_t* out, size_t capacity, bool useB, int sleepA,
                     const uint8_t colours[TXTGEN_LINE_COLOURS],
                     const uint8_t immediates[TXTGEN_IMMEDIATES]);

// The screen column, from the text's first pixel, of immediate `index`'s
// leftmost pixel (its bit 7) in kernel A or B: 4 x its first character,
// plus one for the three A copies drawn a pixel right (PlusCart shifts
// their bytes left; a bitmap stores them as they land).
int txtgen_column32(bool useB, int index);

// Writes the setup block for the kernel and frame variant: player 0 and 1
// positions, NUSIZ0, NUSIZ1, VDELP0, VDELP1, HMP0, HMP1. Returns 0 for an
// unknown kernel, else TXTGEN_SETUP_BYTES.
size_t txtgen_setup(uint8_t out[TXTGEN_SETUP_BYTES], int columns,
                    unsigned parity);

#endif  // TXTGEN_H

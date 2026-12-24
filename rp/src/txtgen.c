/**
 * File: txtgen.c
 * Author: Diego Parrilla Santamaría
 * Date: November 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The text ROM's page generator (see txtgen.h and
 * target/atari2600/txttool.py, which is the same generator in Python).
 *
 * 32 columns: the kernel templates and their patch offsets are the
 * PlusCart/UnoCart menu's (https://github.com/Al-Nafuur/United-Carts-of-Atari,
 * source/STM32firmware/PlusCart/Src/cartridge_firmware.c: kernel_a,
 * kernel_b, mac_kernel_a, mac_kernel_a_both, mac_kernel_b_both; GPL-3, like
 * this repository), unchanged. Each kernel is one scanline of unrolled code;
 * kernel A draws characters 0-1, 4-5, 8-9, 12-13, 16-17, 22-23, 26-27,
 * 30-31, kernel B the others, from immediates that each carry two 4-pixel
 * characters (the left one in the high nibble). B with its prefix takes 77
 * cycles and A with its own 75, so a B-A pair is two scanlines exactly: the
 * line boundary falls inside the kernels, as in the PlusCart menu.
 *
 * 12 columns, no flicker: the 48-pixel trick. Each scanline writes the first
 * three sprite bytes before the picture, loads the last three into A, X and
 * Y, and writes them three cycles apart as the beam crosses the players'
 * copies (both players vertically delayed, player 1 eight pixels right of
 * player 0).
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/txtgen.c at commit fb74bc6, unchanged.
 */

#include "include/txtgen.h"

#include <stdbool.h>
#include <string.h>

#include "include/fbconv.h"
#include "include/txt_font.h"

#define TEMPLATE_BYTES 48
#define PATCHES TXTGEN_IMMEDIATES
#define HIGH_NIBBLE_SHIFT 4
#define CHAR_PIXELS 4  // a character's width in pixels, 32 columns
#define NIBBLE_MASK 0x0FU
#define BYTE_MASK 0xFFU
#define BYTE_SHIFT 8
#define SPACE ' '
#define COLUMNS_32 32
#define COLUMNS_12 12
#define SPRITE_BYTES_12 6

typedef struct {
  uint8_t offset;  // the immediate's place in the template
  uint8_t first;   // its left character; the right one follows it
  uint8_t shift;   // 1: the byte is shifted left once
} Patch;

static const uint8_t kernelA[TEMPLATE_BYTES] = {
    0xA2, 0x00, 0xA9, 0x00, 0x85, 0x1C, 0xA9, 0x00, 0x85, 0x1B, 0xA0, 0x00,
    0x8E, 0x1B, 0x00, 0xEA, 0xA2, 0x00, 0xA9, 0x00, 0x85, 0x1C, 0xA9, 0x00,
    0x8D, 0x1C, 0x00, 0x85, 0x10, 0x84, 0x1B, 0x85, 0x10, 0x8E, 0x1B, 0x00,
    0xA9, 0x00, 0x8D, 0x1B, 0x00, 0xA2, 0x80, 0x86, 0x21, 0xEA, 0x85, 0x10};
static const uint8_t kernelB[TEMPLATE_BYTES] = {
    0xA0, 0x00, 0xA9, 0x00, 0x85, 0x1C, 0xA2, 0x00, 0xA9, 0x00, 0x85, 0x1B,
    0xA9, 0x00, 0x85, 0x1B, 0xA9, 0x00, 0x8D, 0x1B, 0x00, 0x86, 0x1C, 0x85,
    0x10, 0x84, 0x1C, 0x85, 0x10, 0xA9, 0x00, 0x8D, 0x1B, 0x00, 0xA9, 0x00,
    0x85, 0x1B, 0xA2, 0x00, 0x86, 0x21, 0x8D, 0x2A, 0x00, 0x8D, 0x10, 0x00};
static const Patch patchA[PATCHES] = {{1, 4, 0},   {3, 8, 0},   {7, 0, 0},
                                      {11, 22, 1}, {17, 26, 1}, {19, 12, 0},
                                      {23, 16, 0}, {37, 30, 1}};
static const Patch patchB[PATCHES] = {{1, 18, 0},  {3, 10, 0}, {7, 14, 0},
                                      {9, 2, 0},   {13, 6, 0}, {17, 20, 0},
                                      {30, 24, 0}, {35, 28, 0}};
static const uint8_t prefixA[] = {0x04, 0x00, 0xEA, 0xEA,
                                  0xEA, 0xEA, 0xEA};  // SLEEP 13
static const uint8_t prefixAFirst[] = {0xEA, 0xEA, 0xEA, 0xEA,
                                       0xEA, 0xEA, 0xEA};  // SLEEP 14
static const uint8_t prefixB[] = {0x85, 0x2A, 0x85, 0x10, 0xEA,
                                  0xEA, 0xEA, 0xEA, 0xEA};
#define PREFIX_B_STROBES 4  // sta HMOVE, sta RESP0: then 10 cycles of NOPs

// 12 columns: player 0 at X12, player 1 eight pixels right; the four late
// writes start SLEEP12 cycles after the loads (cycle 21 of the scanline).
#define X12 56
#define P1_OFFSET_12 8
#define SLEEP12 21
static const uint8_t late12[] = {0x85, 0x1C, 0x86, 0x1B,   // sta GRP1, stx GRP0
                                 0x84, 0x1C, 0x85, 0x1B};  // sty GRP1, sta GRP0

static const uint8_t staWsync[] = {0x85, 0x02};
static const uint8_t zeroSprites[] = {0xA2, 0x00, 0x86, 0x1B, 0x86, 0x1C};
static const uint8_t zeroSpritesVdel[] = {0xA2, 0x00, 0x86, 0x1B,
                                          0x86, 0x1C, 0x86, 0x1B};
#define LDA_IMM 0xA9
#define LDX_IMM 0xA2
#define LDY_IMM 0xA0
#define STA_ZP 0x85
#define GRP0 0x1B
#define GRP1 0x1C
#define COLUP0 0x06
#define COLUP1 0x07
#define JMP_ABS 0x4C
#define NOP 0xEA
#define NOP_ZP 0x04  // `nop $00`: 3 cycles, 2 bytes
#define NOP_CYCLES 2
#define NOP_ZP_CYCLES 3

typedef struct {
  uint8_t* out;
  size_t capacity;
  size_t used;
  bool overflow;  // something did not fit: the page is not usable
} Writer;

static uint8_t* reserve(Writer* writer, size_t bytes) {
  if (writer->overflow || writer->used + bytes > writer->capacity) {
    writer->overflow = true;
    return NULL;
  }
  uint8_t* where = writer->out + writer->used;
  writer->used += bytes;
  return where;
}

static void put(Writer* writer, const uint8_t* bytes, size_t count) {
  uint8_t* where = reserve(writer, count);
  if (where) memcpy(where, bytes, count);
}

static void putByte(Writer* writer, uint8_t byte) { put(writer, &byte, 1); }

// `cycles` (2 or more) of NOPs, as txttool.py's sleep().
static void sleepCycles(Writer* writer, int cycles) {
  if (cycles & 1) {
    putByte(writer, NOP_ZP);
    putByte(writer, 0x00);
    cycles -= NOP_ZP_CYCLES;
  }
  for (; cycles > 0; cycles -= NOP_CYCLES) putByte(writer, NOP);
}

static uint8_t glyphRow(char chr, int row) {
  const int code = (unsigned char)chr;
  const int index = (code >= TXT_FONT_FIRST && code <= TXT_FONT_LAST)
                        ? code - TXT_FONT_FIRST
                        : SPACE - TXT_FONT_FIRST;
  return txtFont[index][row] & NIBBLE_MASK;
}

static uint8_t twoChars(const char* text, int first, int row) {
  return (uint8_t)((glyphRow(text[first], row) << HIGH_NIBBLE_SHIFT) |
                   glyphRow(text[first + 1], row));
}

static void kernel(Writer* writer, const uint8_t* template,
                   const Patch* patches, const char* text, int row) {
  uint8_t* code = reserve(writer, TEMPLATE_BYTES);
  if (!code) return;
  memcpy(code, template, TEMPLATE_BYTES);
  for (int i = 0; i < PATCHES; i++) {
    const Patch* patch = &patches[i];
    const uint8_t pair = twoChars(text, patch->first, row);
    code[patch->offset] = (uint8_t)((pair << patch->shift) & BYTE_MASK);
  }
}

static void kernel12(Writer* writer, const char* text, int row) {
  uint8_t sprite[SPRITE_BYTES_12];
  for (int i = 0; i < SPRITE_BYTES_12; i++) {
    sprite[i] = twoChars(text, 2 * i, row);
  }
  const uint8_t early[] = {LDA_IMM,   sprite[0], STA_ZP,   GRP0,      LDA_IMM,
                           sprite[1], STA_ZP,    GRP1,     LDA_IMM,   sprite[2],
                           STA_ZP,    GRP0,      LDY_IMM,  sprite[5], LDX_IMM,
                           sprite[4], LDA_IMM,   sprite[3]};
  put(writer, early, sizeof(early));
  sleepCycles(writer, SLEEP12);
  put(writer, late12, sizeof(late12));
  put(writer, staWsync, sizeof(staWsync));
}

static void kernel32(Writer* writer, const char* text, int row,
                     unsigned parity) {
  if ((parity + (unsigned)row) & 1U) {
    put(writer, prefixB, sizeof(prefixB));
    kernel(writer, kernelB, patchB, text, row);
  } else {
    if (row == 0) {
      put(writer, prefixAFirst, sizeof(prefixAFirst));
    } else {
      put(writer, prefixA, sizeof(prefixA));
    }
    kernel(writer, kernelA, patchA, text, row);
  }
}

size_t txtgen_line32(uint8_t* out, size_t capacity, bool useB, int sleepA,
                     const uint8_t colours[TXTGEN_LINE_COLOURS],
                     const uint8_t immediates[TXTGEN_IMMEDIATES]) {
  Writer writer = {out, capacity, 0, false};
  if (useB) {
    put(&writer, prefixB, PREFIX_B_STROBES);
  } else if (sleepA > TXTGEN_COLOUR_CYCLES) {
    sleepCycles(&writer, sleepA - TXTGEN_COLOUR_CYCLES);
  }
  const uint8_t colour[] = {LDA_IMM, colours[0], STA_ZP, COLUP0,
                            LDA_IMM, colours[1], STA_ZP, COLUP1};
  put(&writer, colour, sizeof(colour));
  uint8_t* code = reserve(&writer, TEMPLATE_BYTES);
  if (!code) return 0;
  memcpy(code, useB ? kernelB : kernelA, TEMPLATE_BYTES);
  const Patch* patches = useB ? patchB : patchA;
  for (int i = 0; i < PATCHES; i++) code[patches[i].offset] = immediates[i];
  return writer.used;
}

int txtgen_column32(bool useB, int index) {
  const Patch* patch = &(useB ? patchB : patchA)[index];
  return (CHAR_PIXELS * patch->first) + patch->shift;
}

// One line of text: a colour scanline, TXT_CHAR_HEIGHT kernel scanlines, one
// that clears the players, `gapLines` empty. It starts anywhere in a
// scanline early enough for the colour stores, and ends at the start of one.
static void textLine(Writer* writer, const char* line, int columns,
                     unsigned parity, uint8_t colour, int gapLines) {
  char text[TXTGEN_COLUMNS_MAX];
  memset(text, SPACE, sizeof(text));
  const size_t len = strnlen(line, (size_t)columns);
  memcpy(text, line, len);

  const uint8_t setColour[] = {LDA_IMM, colour, STA_ZP, COLUP0, STA_ZP, COLUP1};
  put(writer, setColour, sizeof(setColour));
  put(writer, staWsync, sizeof(staWsync));
  for (int row = 0; row < TXT_CHAR_HEIGHT; row++) {
    if (columns == COLUMNS_12) {
      kernel12(writer, text, row);
    } else {
      kernel32(writer, text, row, parity);
    }
  }
  if (columns == COLUMNS_12) {
    put(writer, zeroSpritesVdel, sizeof(zeroSpritesVdel));
  } else {
    put(writer, zeroSprites, sizeof(zeroSprites));
  }
  put(writer, staWsync, sizeof(staWsync));
  for (int gap = 0; gap < gapLines; gap++) {
    put(writer, staWsync, sizeof(staWsync));
  }
}

static void padAndReturn(Writer* writer, int used, int scanlines,
                         uint16_t doneAddr) {
  for (int pad = used; pad < scanlines; pad++) {
    put(writer, staWsync, sizeof(staWsync));
  }
  const uint8_t jumpBack[] = {JMP_ABS, (uint8_t)(doneAddr & BYTE_MASK),
                              (uint8_t)(doneAddr >> BYTE_SHIFT)};
  put(writer, jumpBack, sizeof(jumpBack));
}

size_t txtgen_page(uint8_t* out, size_t capacity, const char* const* lines,
                   int lineCount, const TxtgenShape* shape) {
  const int columns = shape->columns;
  if (columns != COLUMNS_32 && columns != COLUMNS_12) return 0;
  const int lineScanlines = 1 + TXT_CHAR_HEIGHT + 1 + shape->gapLines;
  if (lineCount * lineScanlines > shape->scanlines) return 0;

  Writer writer = {out, capacity, 0, false};
  for (int line = 0; line < lineCount; line++) {
    textLine(&writer, lines[line], columns, shape->parity, shape->colour,
             shape->gapLines);
  }
  padAndReturn(&writer, lineCount * lineScanlines, shape->scanlines,
               shape->doneAddr);
  return writer.overflow ? 0 : writer.used;
}

// --- The QR screen -----------------------------------------------------------
// A playfield row repeated for `lines` scanlines, as a loop:
//
//       ldx #lines
//   loop:
//       lda #PF0L / sta PF0, lda #PF1L / sta PF1, lda #PF2L / sta PF2
//       SLEEP 13
//       lda #PF0R / sta PF0, lda #PF1R / sta PF1
//       SLEEP 6
//       lda #PF2R / sta PF2
//       sta WSYNC
//       dex
//       bne loop
//
// With the loop's first store starting at cycle S (5 on every pass after the
// first: dex and a taken bne after the WSYNC), the stores end at S+5, S+10,
// S+15 (left half: PF0 before 22, PF1 before 28, PF2 before 38), S+33, S+38
// (right half: PF0 28-49, PF1 39-54) and S+49 (PF2 50-65). Any S from 5 to
// 11 keeps every store at least 4 cycles inside its window; the first pass
// is padded into that range, and a loop never lets its bne cross a page (a
// taken branch across one takes a cycle more): the code jumps to the next
// page first. The loop ends 4 cycles into the scanline after its last.
#define PF0 0x0D
#define PF1 0x0E
#define PF2 0x0F
#define CTRLPF 0x0A
#define COLUPF 0x08
#define DEX 0xCA
#define BNE 0xD0
#define PAGE 256U
#define ROW_SLEEP_1 13
#define ROW_SLEEP_2 6
#define ROW_FIRST_MIN 5  // the first store's earliest start (cycle S)
#define ROW_FIRST_MAX 11
#define ROW_EXIT_CYCLE 4  // where a loop leaves the scanline after its last
#define LDX_CYCLES 2
#define JMP_CYCLES 3
#define LDX_BYTES 2
#define BRANCH_BYTES 2
#define QR_LIT 1U

// The loop's bytes from its label to the end of its bne.
static size_t rowLoopBytes(void) {
  const size_t stores = FBCONV_PF_BYTES * 4U;  // lda #imm, sta zp
  const size_t sleeps = 2U + ((ROW_SLEEP_1 - NOP_ZP_CYCLES) / NOP_CYCLES) +
                        (ROW_SLEEP_2 / NOP_CYCLES);
  return stores + sleeps + sizeof(staWsync) + 1U + BRANCH_BYTES;
}

// The cycles to sleep before `ldx` so the first pass's stores start at
// ROW_FIRST_MIN or later (never 1: no instruction takes one cycle), or -1
// when the code starts too late in its scanline.
static int rowPad(int start) {
  const int first = start + LDX_CYCLES;
  int pad = first < ROW_FIRST_MIN ? ROW_FIRST_MIN - first : 0;
  if (pad == 1) pad = NOP_CYCLES;
  return (first + pad > ROW_FIRST_MAX) ? -1 : pad;
}

static size_t sleepBytes(int cycles) {
  if (cycles <= 0) return 0;
  return (cycles & 1) ? 2U + (size_t)((cycles - NOP_ZP_CYCLES) / NOP_CYCLES)
                      : (size_t)(cycles / NOP_CYCLES);
}

static bool crossesPage(size_t label) {
  return (label / PAGE) != ((label + rowLoopBytes() - 1U) / PAGE);
}

// Emits the row loop; `cycle` is where the code starts in its scanline, and
// becomes where it ends (ROW_EXIT_CYCLE). Returns false when it cannot be
// timed (the code before it ended too late in its scanline).
static bool rowLoop(Writer* writer, const uint8_t* playfield, int lines,
                    int* cycle) {
  int start = *cycle;
  int pad = rowPad(start);
  if (pad < 0) return false;
  if (crossesPage(writer->used + sleepBytes(pad) + LDX_BYTES)) {
    // jmp to the next page, and start the loop there.
    const size_t target = ((writer->used / PAGE) + 1U) * PAGE;
    const size_t address = TXTGEN_PAGE_BASE + target;
    const uint8_t jump[] = {JMP_ABS, (uint8_t)(address & BYTE_MASK),
                            (uint8_t)(address >> BYTE_SHIFT)};
    put(writer, jump, sizeof(jump));
    while (!writer->overflow && writer->used < target) putByte(writer, NOP);
    start += JMP_CYCLES;
    pad = rowPad(start);
    if (pad < 0) return false;
  }
  if (pad > 0) sleepCycles(writer, pad);
  const uint8_t loadX[] = {LDX_IMM, (uint8_t)lines};
  put(writer, loadX, sizeof(loadX));
  const size_t label = writer->used;
  const uint8_t left[] = {LDA_IMM, playfield[0], STA_ZP, PF0,
                          LDA_IMM, playfield[1], STA_ZP, PF1,
                          LDA_IMM, playfield[2], STA_ZP, PF2};
  put(writer, left, sizeof(left));
  sleepCycles(writer, ROW_SLEEP_1);
  const uint8_t right[] = {LDA_IMM, playfield[3], STA_ZP, PF0,
                           LDA_IMM, playfield[4], STA_ZP, PF1};
  put(writer, right, sizeof(right));
  sleepCycles(writer, ROW_SLEEP_2);
  const uint8_t last[] = {LDA_IMM, playfield[5], STA_ZP, PF2};
  put(writer, last, sizeof(last));
  put(writer, staWsync, sizeof(staWsync));
  putByte(writer, DEX);
  putByte(writer, BNE);
  const size_t next = writer->used + 1U;
  putByte(writer, (uint8_t)((label - next) & BYTE_MASK));  // backwards
  *cycle = ROW_EXIT_CYCLE;
  return true;
}

// The code's row `moduleY` (or a quiet-zone row, -1): 40 pixels, the
// light modules and the quiet zone lit, as playfield bytes.
static void codeRow(const TxtgenQr* screen, int moduleY, uint8_t* playfield) {
  uint8_t pixels[FBCONV_WIDTH];
  memset(pixels, QR_LIT, sizeof(pixels));
  if (moduleY >= 0) {
    const int left = (FBCONV_WIDTH - screen->size) / 2;
    for (int moduleX = 0; moduleX < screen->size; moduleX++) {
      if (screen->modules[(moduleY * screen->size) + moduleX]) {
        pixels[left + moduleX] = 0;
      }
    }
  }
  fbconv_rowToPf(pixels, playfield);
}

bool txtgen_qrLayout(const TxtgenQr* screen, TxtgenQrLayout* layout) {
  const int lineScanlines = 1 + TXT_CHAR_HEIGHT + 1 + screen->gapLines;
  const int text = (screen->aboveCount + screen->belowCount) * lineScanlines;
  const int room = screen->scanlines - text;
  // A text line on each side: the code starts and ends at known cycles.
  if (screen->aboveCount < 1 || screen->belowCount < 1) return false;
  if (screen->size <= 0 || screen->size > FBCONV_WIDTH || room <= 0) {
    return false;
  }
  // As many scanlines a module as leave 1.5 modules of quiet zone above and
  // below (2 x 1.5 = 3 modules), up to TXTGEN_QR_LINES_MAX.
  int perModule = (2 * room) / ((2 * screen->size) + TXTGEN_QR_QUIET_HALVES);
  if (perModule > TXTGEN_QR_LINES_MAX) perModule = TXTGEN_QR_LINES_MAX;
  if (perModule < 1) return false;
  int quiet = (room - (screen->size * perModule)) / 2;
  const int quietMax = TXTGEN_QR_QUIET_MODULES_MAX * perModule;
  if (quiet > quietMax) quiet = quietMax;
  if (quiet < 1) return false;
  layout->linesPerModule = perModule;
  layout->quietLines = quiet;
  layout->textTop = 0;
  layout->codeTop = (screen->aboveCount * lineScanlines) + quiet;
  layout->belowTop = layout->codeTop + (screen->size * perModule) + quiet;
  layout->used = layout->belowTop + (screen->belowCount * lineScanlines);
  return layout->used <= screen->scanlines;
}

size_t txtgen_qrPage(uint8_t* out, size_t capacity, const TxtgenQr* screen,
                     TxtgenQrLayout* layout) {
  if (screen->columns != COLUMNS_32 && screen->columns != COLUMNS_12) return 0;
  if (!txtgen_qrLayout(screen, layout)) return 0;
  Writer writer = {out, capacity, 0, false};
  // The playfield: not reflected (the right half is its own), the code's
  // colour, nothing drawn until the code's rows.
  const uint8_t setUp[] = {LDA_IMM, 0,     STA_ZP,  CTRLPF,
                           STA_ZP,  PF0,   STA_ZP,  PF1,
                           STA_ZP,  PF2,   LDA_IMM, screen->codeColour,
                           STA_ZP,  COLUPF};
  put(&writer, setUp, sizeof(setUp));
  for (int line = 0; line < screen->aboveCount; line++) {
    textLine(&writer, screen->above[line], screen->columns, screen->parity,
             screen->textColour, screen->gapLines);
  }
  int cycle = 0;
  uint8_t playfield[FBCONV_PF_BYTES];
  codeRow(screen, -1, playfield);
  bool timed = rowLoop(&writer, playfield, layout->quietLines, &cycle);
  for (int moduleY = 0; moduleY < screen->size && timed; moduleY++) {
    codeRow(screen, moduleY, playfield);
    timed = rowLoop(&writer, playfield, layout->linesPerModule, &cycle);
  }
  codeRow(screen, -1, playfield);
  timed = timed && rowLoop(&writer, playfield, layout->quietLines, &cycle);
  if (!timed) return 0;
  // 4 cycles into the scanline after the code: clear the playfield before
  // it starts (cycle 22); this scanline is the next text line's colour one.
  const uint8_t clear[] = {LDA_IMM, 0, STA_ZP, PF0, STA_ZP, PF1, STA_ZP, PF2};
  put(&writer, clear, sizeof(clear));
  for (int line = 0; line < screen->belowCount; line++) {
    textLine(&writer, screen->below[line], screen->columns, screen->parity,
             screen->textColour, screen->gapLines);
  }
  padAndReturn(&writer, layout->used, screen->scanlines, screen->doneAddr);
  return writer.overflow ? 0 : writer.used;
}

#if defined(TXTGEN_QR_BANKS) && (TXTGEN_QR_BANKS != 0)
// --- The QR screen across a banked ROM's pages (TXTGEN_QR_BANKS) -------------
// Compiled only where it is asked for: in this file beside the rest, it
// changed how the compiler inlined the other functions, and with it the code
// of every build that has them.
//
// The same screen as txtgen_qrPage's, cut where a hop to the next bank has
// room. A hop is 10 cycles: the page's jmp, then the trampoline's bit and
// jmp.
//  - Between two text lines: at the start of the second's colour scanline,
//    as the text pages are cut.
//  - After the text above: its last line gives up its last gap scanline,
//    which becomes the code's page's first `sta WSYNC`, so the code starts
//    at cycle 0 as in the single page. A hop straight before a row loop
//    would start its stores at cycle 12, past ROW_FIRST_MAX.
//  - After the code, once the playfield is cleared (cycle 15): the hop lands
//    at cycle 25 of what is the first line below's colour scanline.
// The code is a page of its own, from the page's first byte: its row loops
// keep their branches off the page boundaries counted from there. The
// pieces are txtgen_qrPage's, which stays as it is.

// A background colour (TxtgenBanks' backColour, not 0): the text bands above
// and below the code have it, the code's scanlines do not (a dark module is
// the background: black). The 32-column kernel B strobes HMOVE at the start
// of its scanline, which blanks that scanline's first 8 pixels: over a
// colour, black dashes at the left of every text line. So the text bands
// also carry the text ROMs' border mask, 12 pixels of black playfield at
// both edges, and the pages change the playfield's state where a band meets
// the code:
//  - The text bands: COLUBK the colour, PF0 the mask, the playfield
//    reflected, COLUPF black, PF1 and PF2 clear. Set at the start of the
//    first page, on its first scanline (a text line's colour scanline): the
//    stores end 5 to 26 cycles after the page's entry, so on a screen's
//    first frame that one scanline can still show part of what was there
//    before. From the next frame on they store what the screen left.
//  - Into the code: the quiet zone's first scanline is written out, not
//    looped. Its row is the same in both halves, so its stores need no
//    cycle of their own; all end before the first pixel (cycle 22) or their
//    own window: COLUBK black at 5, CTRLPF at 8, COLUPF at 13, PF0 at 18,
//    PF1 at 23, PF2 at 28. The loops after it start as without a colour.
//  - Out of the code: on the scanline after its last, from the loop's exit
//    at cycle 4 with X 0: COLUBK the colour at 9, COLUPF black at 12, PF1 and
//    PF2 clear at 15 and 18, PF0 the mask at 23 (its three mask bits were
//    lit already, and the fourth is drawn after cycle 26), CTRLPF at 28. The
//    hop then lands at cycle 38 of the first line below's colour scanline.
#define COLUBK 0x09
#define STX_ZP 0x86
#define BAND_PF0 0x70     // the border mask: the playfield's first 12 pixels
#define BAND_CTRLPF 0x31  // reflected: the last 12 too (as the text ROMs)
#define PF_HALF (FBCONV_PF_BYTES / 2)

// Lines `first` to `first + count - 1` of the text above: the playfield's
// setup before the first (the code's, or with a background colour the text
// bands'), the last without its last gap scanline.
static size_t qrAbovePage(uint8_t* out, size_t capacity, const TxtgenQr* screen,
                          int first, int count, uint8_t backColour,
                          uint16_t doneAddr) {
  Writer writer = {out, capacity, 0, false};
  if (first == 0 && backColour != 0) {
    const uint8_t band[] = {LDA_IMM,    BAND_PF0, STA_ZP,  PF0,     LDA_IMM,
                            backColour, STA_ZP,   COLUBK,  LDA_IMM, BAND_CTRLPF,
                            STA_ZP,     CTRLPF,   LDA_IMM, 0,       STA_ZP,
                            COLUPF,     STA_ZP,   PF1,     STA_ZP,  PF2};
    put(&writer, band, sizeof(band));
  } else if (first == 0) {
    const uint8_t setUp[] = {LDA_IMM, 0,     STA_ZP,  CTRLPF,
                             STA_ZP,  PF0,   STA_ZP,  PF1,
                             STA_ZP,  PF2,   LDA_IMM, screen->codeColour,
                             STA_ZP,  COLUPF};
    put(&writer, setUp, sizeof(setUp));
  }
  for (int line = first; line < first + count; line++) {
    const bool last = line == screen->aboveCount - 1;
    textLine(&writer, screen->above[line], screen->columns, screen->parity,
             screen->textColour, screen->gapLines - (last ? 1 : 0));
  }
  padAndReturn(&writer, 0, 0, doneAddr);
  return writer.overflow ? 0 : writer.used;
}

// The code: the gap scanline the text above left, the quiet zone and the
// module rows, then the playfield cleared; with a background colour, the
// playfield's state changed on the way in and out (above).
static size_t qrCodePage(uint8_t* out, size_t capacity, const TxtgenQr* screen,
                         const TxtgenQrLayout* layout, uint8_t backColour,
                         uint16_t doneAddr) {
  Writer writer = {out, capacity, 0, false};
  put(&writer, staWsync, sizeof(staWsync));
  int cycle = 0;
  uint8_t playfield[FBCONV_PF_BYTES];
  codeRow(screen, -1, playfield);
  int quietTop = layout->quietLines;
  if (backColour != 0) {
    // Written out, the row must be the same in both halves.
    if (memcmp(playfield, playfield + PF_HALF, PF_HALF) != 0) return 0;
    const uint8_t enter[] = {LDA_IMM, 0,      STA_ZP,  COLUBK,
                             STA_ZP,  CTRLPF, LDA_IMM, screen->codeColour,
                             STA_ZP,  COLUPF, LDA_IMM, playfield[0],
                             STA_ZP,  PF0,    LDA_IMM, playfield[1],
                             STA_ZP,  PF1,    LDA_IMM, playfield[2],
                             STA_ZP,  PF2};
    put(&writer, enter, sizeof(enter));
    put(&writer, staWsync, sizeof(staWsync));
    quietTop--;
  }
  bool timed = quietTop == 0 || rowLoop(&writer, playfield, quietTop, &cycle);
  for (int moduleY = 0; moduleY < screen->size && timed; moduleY++) {
    codeRow(screen, moduleY, playfield);
    timed = rowLoop(&writer, playfield, layout->linesPerModule, &cycle);
  }
  codeRow(screen, -1, playfield);
  timed = timed && rowLoop(&writer, playfield, layout->quietLines, &cycle);
  if (!timed) return 0;
  if (backColour != 0) {
    const uint8_t leave[] = {LDA_IMM,     backColour, STA_ZP, COLUBK, STX_ZP,
                             COLUPF,      STX_ZP,     PF1,    STX_ZP, PF2,
                             LDA_IMM,     BAND_PF0,   STA_ZP, PF0,    LDA_IMM,
                             BAND_CTRLPF, STA_ZP,     CTRLPF};
    put(&writer, leave, sizeof(leave));
  } else {
    const uint8_t clear[] = {LDA_IMM, 0, STA_ZP, PF0, STA_ZP, PF1, STA_ZP, PF2};
    put(&writer, clear, sizeof(clear));
  }
  padAndReturn(&writer, 0, 0, doneAddr);
  return writer.overflow ? 0 : writer.used;
}

// Lines `first` to `first + count - 1` of the text below; after the last
// one, the screen's empty scanlines.
static size_t qrBelowPage(uint8_t* out, size_t capacity, const TxtgenQr* screen,
                          const TxtgenQrLayout* layout, int first, int count,
                          uint16_t doneAddr) {
  Writer writer = {out, capacity, 0, false};
  for (int line = first; line < first + count; line++) {
    textLine(&writer, screen->below[line], screen->columns, screen->parity,
             screen->textColour, screen->gapLines);
  }
  const bool last = first + count == screen->belowCount;
  padAndReturn(&writer, last ? layout->used : 0, last ? screen->scanlines : 0,
               doneAddr);
  return writer.overflow ? 0 : writer.used;
}

static uint16_t bankNext(const TxtgenBanks* banks, int page) {
  return (uint16_t)(banks->nextAddr + (page * banks->nextStep));
}

// The screen's parts, in the order they are written.
#define QR_PART_ABOVE 0
#define QR_PART_CODE 1
#define QR_PART_BELOW 2

int txtgen_qrBankPages(const TxtgenBanks* banks, const TxtgenQr* screen,
                       TxtgenQrLayout* layout, size_t* sizes) {
  if (screen->columns != COLUMNS_32 && screen->columns != COLUMNS_12) return 0;
  if (!txtgen_qrLayout(screen, layout)) return 0;
  // The cut before the code takes a gap scanline from the text above.
  if (screen->gapLines < 1) return 0;
  int page = 0;
  // The text above, then the code, then the text below. A page of text
  // holds as many of the lines left as fit; the code counts as one line.
  for (int part = QR_PART_ABOVE; part <= QR_PART_BELOW; part++) {
    int lines = 1;
    if (part == QR_PART_ABOVE) lines = screen->aboveCount;
    if (part == QR_PART_BELOW) lines = screen->belowCount;
    int first = 0;
    while (first < lines) {
      if (page >= banks->maxPages) return 0;
      uint8_t* out = banks->first + ((size_t)page * banks->stride);
      const uint16_t next = bankNext(banks, page);
      size_t bytes = 0;
      int count = lines - first;
      while (count > 0) {
        if (part == QR_PART_ABOVE) {
          bytes = qrAbovePage(out, banks->capacity, screen, first, count,
                              banks->backColour, next);
        } else if (part == QR_PART_CODE) {
          bytes = qrCodePage(out, banks->capacity, screen, layout,
                             banks->backColour, next);
        } else {
          const bool last = first + count == screen->belowCount;
          bytes = qrBelowPage(out, banks->capacity, screen, layout, first,
                              count, last ? banks->lastAddr : next);
        }
        if (bytes != 0) break;
        count--;
      }
      if (bytes == 0) return 0;
      if (sizes != NULL) sizes[page] = bytes;
      first += count;
      page++;
    }
  }
  return page;
}
#endif  // TXTGEN_QR_BANKS

size_t txtgen_setup(uint8_t out[TXTGEN_SETUP_BYTES], int columns,
                    unsigned parity) {
  // P0 x, P1 x, NUSIZ0, NUSIZ1, VDELP0, VDELP1, HMP0, HMP1.
  static const uint8_t setup32[TXTGEN_SETUP_BYTES] = {0,    48,   0x03, 0x03,
                                                      0x00, 0x00, 0xC0, 0x80};
  static const uint8_t setup12[TXTGEN_SETUP_BYTES] = {
      X12, X12 + P1_OFFSET_12, 0x03, 0x03, 0x01, 0x01, 0x00, 0x00};
  static const uint8_t oddP0X32 = 3;
  if (columns == COLUMNS_32) {
    memcpy(out, setup32, TXTGEN_SETUP_BYTES);
    if (parity & 1U) out[0] = oddP0X32;
  } else if (columns == COLUMNS_12) {
    memcpy(out, setup12, TXTGEN_SETUP_BYTES);
  } else {
    return 0;
  }
  return TXTGEN_SETUP_BYTES;
}

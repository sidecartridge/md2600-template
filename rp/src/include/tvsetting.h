/**
 * File: tvsetting.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The console's TV standard, PAL or NTSC, and each one's
 * figures as data. One image holds both ROM sets; before serving, the app
 * asks Booster's poweronTvStandard() (poweron.h), which reads the global
 * setting TV_STANDARD in place, and serves PAL unless it says NTSC
 * (tvsetting_standard). The value is the standard the user forces in Booster's
 * web pages, or else the one of the console Booster last ran on: a board moved
 * to another console keeps the old one until Booster runs there once. An app
 * reads the global settings, never saves them.
 */

#ifndef TVSETTING_H
#define TVSETTING_H

#include <stdint.h>

#include "poweron.h"

typedef enum {
  TV_PAL = 0,
  TV_NTSC = 1,
  TV_STANDARDS = 2,
} tv_standard_t;

// What differs between the standards for a 2600 program and the board.
typedef struct {
  const char* name;       // the setting's value: "PAL", "NTSC"
  uint32_t lines;         // a frame's lines
  uint32_t framesPerSec;  // its frame rate, rounded
  uint32_t cpuHz;         // the 6507's clock
} TvFigures;

extern const TvFigures tvFigures[TV_STANDARDS];

// The standard to serve for Booster's answer: NTSC on POWERON_TV_NTSC, PAL
// otherwise (POWERON_TV_PAL, and POWERON_TV_UNKNOWN: neither forced nor
// measured, or no settings).
tv_standard_t tvsetting_standard(poweron_tv_t measured);

#endif  // TVSETTING_H

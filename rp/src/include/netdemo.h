/**
 * File: netdemo.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The network's two demos: a text file on the banked text's
 * program, and a picture on the bitmap's, both fetched from this repository's
 * examples/network on GitHub. The page: docs/network.md.
 */

#ifndef NETDEMO_H
#define NETDEMO_H

#include <stdbool.h>
#include <stdint.h>

#include "romemul.h"
#include "tvsetting.h"

bool nettext_start(RomemulEntry* rom, const uint8_t* image,
                   tv_standard_t standard);
void nettext_poll(void);

bool netpicture_start(RomemulEntry* rom, const uint8_t* image,
                      tv_standard_t standard);
void netpicture_poll(void);

#endif  // NETDEMO_H

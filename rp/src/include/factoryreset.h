/**
 * File: factoryreset.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The app's part of a factory reset: erase the sector of
 * Booster's global settings (the Wi-Fi's, the app selected). Without them the
 * power-on check runs Booster, whose first setup clears the rest. The only
 * thing an app ever does to those settings but read them.
 */

#ifndef FACTORYRESET_H
#define FACTORYRESET_H

// Erase the global settings, with the console running: the bus engine serves
// from SRAM and core 1's capture runs from it. Core 0 waits, its interrupts
// off, for the erase: longer than the hand-over's wait, so it comes before
// the hand-over, never after the trigger.
void factoryreset_eraseSettings(void);

#endif  // FACTORYRESET_H

/**
 * File: sdcard.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: rp/src/sdcard.c's stand-in on emuMD2600, whose card is a folder
 * of this computer: the emulator's own, and what it has not of sdcard.h, the
 * card that goes and comes back. A script pulls it: `140 set emuCardPulled 1`.
 */

// The two below do as the real ones: they remember what to mount with, and the
// root is a folder that is always there.
#define sdcard_ensureFolder emulatorEnsureFolder
#define sdcard_initFilesystem emulatorInit
#include "emumd2600/runtime/template/sdcard.c"
#undef sdcard_ensureFolder
#undef sdcard_initFilesystem

#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

// Set by a run's script. FatFs still answers, as it does from its cache.
volatile uint32_t emuCardPulled;

static FATFS* volume;  // NULL until sdcard_initFilesystem(): nothing is mounted
static char folder[SDCARD_FOLDER_NAME_MAX];
static absolute_time_t next;
static uint32_t recoveries;

sdcard_status_t sdcard_ensureFolder(const char* folderName) {
  if (folderName == NULL || folderName[0] == '\0' ||
      strcmp(folderName, "/") == 0) {
    return SDCARD_INIT_OK;
  }
  return emulatorEnsureFolder(folderName);
}

sdcard_status_t sdcard_initFilesystem(FATFS* fsPtr, const char* folderName) {
  s_mounted = false;
  if (fsPtr == NULL || folderName == NULL || folderName[0] == '\0') {
    return SDCARD_INIT_ERROR;
  }
  volume = fsPtr;
  (void)snprintf(folder, sizeof(folder), "%s", folderName);
  return sdcard_remount();
}

bool sdcard_checkPresence(void) {
  if (emuCardPulled != 0U) s_mounted = false;
  return s_mounted;
}

sdcard_status_t sdcard_remount(void) {
  s_mounted = false;
  if (volume == NULL) return SDCARD_INIT_ERROR;
  if (emuCardPulled != 0U || sdcard_mountFilesystem(volume, "0:") != FR_OK) {
    return SDCARD_MOUNT_ERROR;
  }
  const sdcard_status_t status = sdcard_ensureFolder(folder);
  s_mounted = status == SDCARD_INIT_OK;
  return status;
}

sdcard_status_t sdcard_recoverAtBoot(sdcard_status_t status) { return status; }

uint32_t sdcard_getRemountRecoveries(void) { return recoveries; }

void sdcard_pollRemount(void) {
  if (volume == NULL || !time_reached(next)) return;
  next = make_timeout_time_ms(SDCARD_REMOUNT_RETRY_MS);
  if (s_mounted) {
    (void)sdcard_checkPresence();
  } else if (sdcard_remount() == SDCARD_INIT_OK) {
    recoveries++;
  }
}

// A microSD card in memory, for a host test: the real FatFs with the app's own
// options on it, and sdcard.h's calls as rp/src/sdcard.c answers them. Include
// it once, in the test, whose first line and second have, each in one line:
//   units: ... fatfs-sdk/src/ff15/source/ff.c
//     fatfs-sdk/src/ff15/source/ffsystem.c fatfs-sdk/src/ff15/source/ffunicode.c
//   defines: -I../../rp/src/ff -isystem ../../fatfs-sdk/src/ff15/source
#ifndef RAMCARD_H
#define RAMCARD_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "diskio.h"
#include "ff.h"
#include "include/sdcard.h"
#include "test.h"

#define RAMCARD_SECTORS 70000U  // 34 MB: FAT16

// Out of its slot: every access fails.
static bool ramcardPulled;

static uint8_t *ramcardBytes;
static FATFS *ramcardVolume;
static char ramcardFolder[SDCARD_FOLDER_NAME_MAX];
static bool ramcardMounted;
static uint32_t ramcardRecoveries;

DSTATUS disk_status(BYTE drive) { return drive == 0 ? 0 : STA_NOINIT; }
DSTATUS disk_initialize(BYTE drive) {
  return drive == 0 && !ramcardPulled ? 0 : STA_NOINIT;
}
DRESULT disk_read(BYTE drive, BYTE *bytes, LBA_t sector, UINT count) {
  if (drive != 0 || ramcardPulled) return RES_ERROR;
  if (sector + count > RAMCARD_SECTORS) return RES_PARERR;
  memcpy(bytes, ramcardBytes + ((size_t)sector * FF_MIN_SS), (size_t)count * FF_MIN_SS);
  return RES_OK;
}
DRESULT disk_write(BYTE drive, const BYTE *bytes, LBA_t sector, UINT count) {
  if (drive != 0 || ramcardPulled) return RES_ERROR;
  if (sector + count > RAMCARD_SECTORS) return RES_PARERR;
  memcpy(ramcardBytes + ((size_t)sector * FF_MIN_SS), bytes, (size_t)count * FF_MIN_SS);
  return RES_OK;
}
DRESULT disk_ioctl(BYTE drive, BYTE command, void *answer) {
  if (drive != 0 || ramcardPulled) return RES_ERROR;
  if (command == GET_SECTOR_COUNT) *(LBA_t *)answer = RAMCARD_SECTORS;
  if (command == GET_BLOCK_SIZE) *(DWORD *)answer = 1;
  return RES_OK;
}
DWORD get_fattime(void) { return ((DWORD)46 << 25) | (1U << 21) | (1U << 16); }  // 1 January 2026

// An empty card, formatted, mounted on `volume` to put the test's files on it.
static inline void ramcard_format(FATFS *volume) {
  static BYTE work[4096];
  const MKFS_PARM format = {.fmt = FM_ANY | FM_SFD};
  ramcardBytes = calloc(RAMCARD_SECTORS, FF_MIN_SS);
  CHECK(ramcardBytes != NULL);
  CHECK_EQ(f_mkfs("0:", &format, work, sizeof(work)), FR_OK);
  CHECK_EQ(f_mount(volume, "0:", 1), FR_OK);
}

static inline void ramcard_write(const char *path, const char *text) {
  FIL file;
  UINT put = 0;
  CHECK_EQ(f_open(&file, path, FA_WRITE | FA_CREATE_NEW), FR_OK);
  CHECK_EQ(f_write(&file, text, (UINT)strlen(text), &put), FR_OK);
  CHECK_EQ(put, strlen(text));
  CHECK_EQ(f_close(&file), FR_OK);
}

FRESULT sdcard_mountFilesystem(FATFS *volume, const char *drive) {
  return f_mount(volume, drive, 1);
}
bool sdcard_dirExist(const char *path) {
  FILINFO entry;
  return f_stat(path, &entry) == FR_OK && (entry.fattrib & AM_DIR) != 0U;
}
sdcard_status_t sdcard_ensureFolder(const char *path) {
  if (path == NULL || path[0] == '\0' || strcmp(path, "/") == 0 || sdcard_dirExist(path)) {
    return SDCARD_INIT_OK;
  }
  return f_mkdir(path) == FR_OK ? SDCARD_INIT_OK : SDCARD_CREATE_FOLDER_ERROR;
}
sdcard_status_t sdcard_remount(void) {
  ramcardMounted = false;
  if (ramcardVolume == NULL) return SDCARD_INIT_ERROR;
  (void)f_mount(NULL, "0:", 0);
  if (sdcard_mountFilesystem(ramcardVolume, "0:") != FR_OK) return SDCARD_MOUNT_ERROR;
  const sdcard_status_t status = sdcard_ensureFolder(ramcardFolder);
  ramcardMounted = status == SDCARD_INIT_OK;
  return status;
}
sdcard_status_t sdcard_initFilesystem(FATFS *volume, const char *folder) {
  ramcardMounted = false;
  if (volume == NULL || folder == NULL || folder[0] == '\0') return SDCARD_INIT_ERROR;
  ramcardVolume = volume;
  (void)snprintf(ramcardFolder, sizeof(ramcardFolder), "%s", folder);
  return sdcard_remount();
}
sdcard_status_t sdcard_recoverAtBoot(sdcard_status_t status) { return status; }
bool sdcard_isMounted(void) { return ramcardMounted; }
bool sdcard_checkPresence(void) {
  if (ramcardPulled) ramcardMounted = false;
  return ramcardMounted;
}
uint32_t sdcard_getRemountRecoveries(void) { return ramcardRecoveries; }
// The real one looks every two seconds, and this one in every hundredth call.
void sdcard_pollRemount(void) {
  static unsigned calls;
  if (ramcardVolume == NULL || ++calls % 100U != 0U || sdcard_checkPresence()) return;
  if (sdcard_remount() == SDCARD_INIT_OK) ramcardRecoveries++;
}
void sdcard_getInfo(FATFS *volume, uint32_t *total, uint32_t *left) {
  DWORD clusters = 0;
  *total = 0;
  *left = 0;
  if (f_getfree("", &clusters, &volume) != FR_OK) return;
  *total = (volume->n_fatent - 2U) * volume->csize / (SDCARD_MEGABYTE / FF_MIN_SS);
  *left = clusters * volume->csize / (SDCARD_MEGABYTE / FF_MIN_SS);
}
bool sdcard_getMountedInfo(uint32_t *total, uint32_t *left) {
  *total = 0;
  *left = 0;
  if (!ramcardMounted) return false;
  sdcard_getInfo(ramcardVolume, total, left);
  return *total != 0U;
}

#endif  // RAMCARD_H

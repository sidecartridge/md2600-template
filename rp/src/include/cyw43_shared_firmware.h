// From rp2350-booster-bootloader (github.com/sidecartridge/rp2350-booster-bootloader)
// booster/src/include/cyw43_shared_firmware.h at commit b7b799f.
// Changed: a build that runs where that flash is not, as the emulator's, may give
// the address. Never on the board: it is Booster's, and fixed.
/**
 * File: cyw43_shared_firmware.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The radio's (CYW43439) firmware, one copy at a fixed address
 * in Booster's region, shared by Booster and the apps.
 *
 * At 0x10BC0000 (the last 256 KB of Booster's 4 MB, booster/src/linker/):
 * a 32-byte header (CYW43_SHARED_FIRMWARE_MAGIC, a version, the Wi-Fi
 * firmware's and the CLM's lengths, where the data starts), then the data:
 * the SDK's firmware blob as it is, the Wi-Fi firmware, padding to 512 bytes,
 * the CLM. Booster's image carries it (cyw43_firmware.c); an app reads it
 * where it is.
 *
 * This header is the SDK's CYW43_CHIPSET_FIRMWARE_INCLUDE_FILE: the radio's
 * driver (cyw43_ll.c) reads the firmware through CYW43_WIFI_FW_LEN,
 * CYW43_CLM_LEN and fw_data, which point at the shared copy instead of an
 * array in the image. Check cyw43SharedFirmwarePresent() before starting the
 * radio.
 */

#ifndef CYW43_SHARED_FIRMWARE_H
#define CYW43_SHARED_FIRMWARE_H

#include <stdbool.h>
#include <stdint.h>

#ifndef CYW43_SHARED_FIRMWARE_ADDR
#define CYW43_SHARED_FIRMWARE_ADDR 0x10BC0000u
#endif
#define CYW43_SHARED_FIRMWARE_SIZE (256u * 1024u)
#define CYW43_SHARED_FIRMWARE_MAGIC0 0x33345943u  // "CY43"
#define CYW43_SHARED_FIRMWARE_MAGIC1 0x4D524946u  // "FIRM"
#define CYW43_SHARED_FIRMWARE_VERSION 1u

typedef struct {
  uint32_t magic0;
  uint32_t magic1;
  uint32_t version;
  uint32_t wifiLength;  // the Wi-Fi firmware, bytes
  uint32_t clmLength;   // the CLM, bytes, after the firmware padded to 512
  uint32_t dataOffset;  // where the data starts, from the header
  uint32_t reserved[2];
} cyw43_shared_firmware_header_t;

#define CYW43_SHARED_FIRMWARE \
  ((const cyw43_shared_firmware_header_t *)CYW43_SHARED_FIRMWARE_ADDR)

// What the radio's driver reads (cyw43_ll.c).
#define CYW43_WIFI_FW_LEN (CYW43_SHARED_FIRMWARE->wifiLength)
#define CYW43_CLM_LEN (CYW43_SHARED_FIRMWARE->clmLength)
#define fw_data \
  ((uintptr_t)CYW43_SHARED_FIRMWARE_ADDR + CYW43_SHARED_FIRMWARE->dataOffset)

// True when the shared copy is there and fits its region.
static inline bool cyw43SharedFirmwarePresent(void) {
  const cyw43_shared_firmware_header_t *h = CYW43_SHARED_FIRMWARE;
  return h->magic0 == CYW43_SHARED_FIRMWARE_MAGIC0 &&
         h->magic1 == CYW43_SHARED_FIRMWARE_MAGIC1 &&
         h->version == CYW43_SHARED_FIRMWARE_VERSION &&
         h->wifiLength > 0 && h->clmLength > 0 &&
         h->dataOffset >= sizeof(cyw43_shared_firmware_header_t) &&
         h->dataOffset + ((h->wifiLength + 511u) & ~511u) + h->clmLength <=
             CYW43_SHARED_FIRMWARE_SIZE;
}

#endif  // CYW43_SHARED_FIRMWARE_H

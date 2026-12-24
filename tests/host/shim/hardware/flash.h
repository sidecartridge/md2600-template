/* The SDK's hardware/flash.h for the host tests: the erase, a function of the
 * test's. */
#ifndef HOST_HARDWARE_FLASH_H
#define HOST_HARDWARE_FLASH_H

#include <stddef.h>
#include <stdint.h>

#define FLASH_SECTOR_SIZE 4096U
void flash_range_erase(uint32_t offset, size_t bytes);

#endif

/* The SDK's hardware/flash.h for the host tests: the flash and its writes are
 * the test's. */
#ifndef HOST_HARDWARE_FLASH_H
#define HOST_HARDWARE_FLASH_H

#include <stddef.h>
#include <stdint.h>

#define FLASH_SECTOR_SIZE 4096U
extern uint8_t host_flash[];
#define XIP_BASE ((uintptr_t)host_flash)
void flash_range_erase(uint32_t offset, size_t bytes);
void flash_range_program(uint32_t offset, const uint8_t *data, size_t bytes);

#endif

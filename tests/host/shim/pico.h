/* The SDK's pico.h for the host tests: the board's header (its pins and its
 * clock), and the names the firmware's timed functions are declared with. */
#ifndef HOST_PICO_H
#define HOST_PICO_H

#define pico_board_cmake_set(...)
#define pico_board_cmake_set_default(...)
#include "boards/include/boards/sidecartridge_vcs_16mb_rp2350b.h"

#define __no_inline_not_in_flash_func(name) name
#define __not_in_flash_func(name) name
#define __uninitialized_ram(name) name
#ifndef __force_inline
#define __force_inline inline __attribute__((always_inline))
#endif

#endif

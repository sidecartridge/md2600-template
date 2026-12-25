/* The SDK's hardware/structs/watchdog.h for the host tests: the registers that
 * a reboot keeps, which are the test's. */
#ifndef HOST_WATCHDOG_H
#define HOST_WATCHDOG_H

#include <stdint.h>

typedef struct {
  uint32_t scratch[8];
} sim_watchdog_t;
extern sim_watchdog_t sim_watchdog;
#define watchdog_hw (&sim_watchdog)

#endif

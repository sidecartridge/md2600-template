/* The SDK's pico/multicore.h for the host tests: core 1, a function of the
 * test's. */
#ifndef HOST_PICO_MULTICORE_H
#define HOST_PICO_MULTICORE_H

void multicore_launch_core1(void (*entry)(void));

#endif

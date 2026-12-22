/* The registers rp/src/handover.c reads, simulated for the host tests: the
 * test defines these functions, and each read of a register calls one. */
#ifndef HOST_SIM_H
#define HOST_SIM_H

#include <stdint.h>

typedef struct { uint32_t gpio_in; } sim_sio_t;
typedef struct { uint32_t timerawl; } sim_timer_t;
typedef struct { uint32_t demcr, dwt_ctrl, dwt_cyccnt; } sim_m33_t;

sim_sio_t* sim_sio(void);
sim_timer_t* sim_timer(void);
sim_m33_t* sim_m33(void);
uint32_t save_and_disable_interrupts(void);
void restore_interrupts(uint32_t status);

#define sio_hw (sim_sio())
#define timer0_hw (sim_timer())
#define m33_hw (sim_m33())
#define M33_DEMCR_TRCENA_BITS 0x01000000U
#define M33_DWT_CTRL_CYCCNTENA_BITS 0x00000001U

#endif

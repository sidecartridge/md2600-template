// units: rp/src/handover.c
// The hand-over's wait for the trigger, on simulated pins and clocks: what it
// takes for the trigger and what it does not. Its speed is the board's.
#include <stdbool.h>
#include <stddef.h>

#include "hardware/structs/sim.h"
#include "include/handover.h"
#include "pico.h"
#include "test.h"

#define CYCLES_PER_US (SYS_CLK_HZ / 1000000U)
#define STAY (HANDOVER_STAY_NS * CYCLES_PER_US / 1000U)
#define READ_CYCLES 4U  // what each register read takes here
#define CE (1U << CE_GPIO)
#define BUS(addr) (CE | ((uint32_t)(addr) << ADDR_GPIO_BASE))
#define TRIGGER BUS(HANDOVER_TRIGGER_ADDR)
#define WAIT_US 100U

// The pins are `pins` from cycle `from` for `cycles`, and BUS(0) otherwise.
typedef struct {
  uint64_t from, cycles;
  uint32_t pins;
} Stretch;

static const Stretch* bus;
static size_t stretches;
static uint64_t now;
static uint32_t timerAtStart;
static bool masked;
static int unmaskedReads;
static sim_m33_t m33;

sim_sio_t* sim_sio(void) {
  static sim_sio_t sio;
  now += READ_CYCLES;
  if (!masked) unmaskedReads++;
  sio.gpio_in = BUS(0);
  for (size_t i = 0; i < stretches; i++) {
    if (now >= bus[i].from && now < bus[i].from + bus[i].cycles) {
      sio.gpio_in = bus[i].pins;
    }
  }
  return &sio;
}

sim_timer_t* sim_timer(void) {
  static sim_timer_t timer;
  now += READ_CYCLES;
  timer.timerawl = timerAtStart + (uint32_t)(now / CYCLES_PER_US);
  return &timer;
}

sim_m33_t* sim_m33(void) {
  now += READ_CYCLES;
  // The counter only runs once it has been enabled.
  if ((m33.demcr & M33_DEMCR_TRCENA_BITS) &&
      (m33.dwt_ctrl & M33_DWT_CTRL_CYCCNTENA_BITS)) {
    m33.dwt_cyccnt = (uint32_t)now;
  }
  return &m33;
}

#define INTERRUPTS 0x5AU
uint32_t save_and_disable_interrupts(void) {
  masked = true;
  return INTERRUPTS;
}
void restore_interrupts(uint32_t status) {
  CHECK_EQ(status, INTERRUPTS);
  masked = false;
}

static bool waitWith(const Stretch* with, size_t count) {
  bus = with;
  stretches = count;
  now = 0;
  unmaskedReads = 0;
  m33 = (sim_m33_t){0};
  const bool seen = handover_waitTrigger(WAIT_US);
  CHECK(!masked);
  CHECK_EQ(unmaskedReads, 0);
  return seen;
}
#define WAIT_WITH(...)                    \
  waitWith((const Stretch[]){__VA_ARGS__}, \
           sizeof((const Stretch[]){__VA_ARGS__}) / sizeof(Stretch))

int main(void) {
  const uint64_t at = 20U * CYCLES_PER_US;
  const uint64_t cycle6507 = 840U * CYCLES_PER_US / 1000U;  // 840 ns

  // The routine's read, one 6507 cycle long: seen, once it has held.
  CHECK(WAIT_WITH({at, cycle6507, TRIGGER}));
  CHECK(now >= at + STAY);
  CHECK(now < at + cycle6507);

  // Never read: false, and only after the whole wait.
  CHECK(!WAIT_WITH({0, 0, 0}));
  CHECK(now >= (uint64_t)WAIT_US * CYCLES_PER_US);
  CHECK(now < (uint64_t)(WAIT_US + 2U) * CYCLES_PER_US);

  // Passed over while the lines settle: not the trigger.
  CHECK(!WAIT_WITH({at, STAY / 2U, TRIGGER}));
  CHECK(!WAIT_WITH({at, STAY - 2U * READ_CYCLES, TRIGGER}));
  // Left and come back to within the hold: the hold starts again.
  CHECK(!WAIT_WITH({at, STAY / 2U, TRIGGER},
                   {at + STAY / 2U + 4U * READ_CYCLES, STAY / 2U, TRIGGER}));
  // Settled for 400 ns only, as the bench's pulse is: seen.
  CHECK(WAIT_WITH({at, 400U * CYCLES_PER_US / 1000U, TRIGGER}));
  // Passed over, then read: the read is seen.
  CHECK(WAIT_WITH({at, STAY / 2U, TRIGGER}, {2U * at, cycle6507, TRIGGER}));
  CHECK(now >= 2U * at + STAY);

  // Another address, one line away on either side, or CE low: never.
  CHECK(!WAIT_WITH({at, cycle6507, BUS(HANDOVER_TRIGGER_ADDR ^ 0x001U)}));
  CHECK(!WAIT_WITH({at, cycle6507, BUS(HANDOVER_TRIGGER_ADDR ^ 0x800U)}));
  CHECK(!WAIT_WITH({at, cycle6507, TRIGGER & ~CE}));

  // The other pins (the buttons, the UART, the LEDs) do not matter.
  const uint32_t others = ~(CE | (0xFFFU << ADDR_GPIO_BASE));
  CHECK(WAIT_WITH({at, cycle6507, TRIGGER | others}));

  // The timer wraps during the wait: the same answers.
  timerAtStart = UINT32_MAX - 5U;
  CHECK(WAIT_WITH({at, cycle6507, TRIGGER}));
  CHECK(!WAIT_WITH({0, 0, 0}));
  CHECK(now >= (uint64_t)WAIT_US * CYCLES_PER_US);

  TEST_END();
}

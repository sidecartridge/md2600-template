#include "hardware/structs/sim.h"

// The memory barrier: a function of the test's, which may act there as the
// other core.
void __dmb(void);

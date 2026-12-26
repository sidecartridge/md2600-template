/**
 * File: benchtest.h
 * Author: Diego Parrilla Santamaría
 * Date: November 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: A loopback test of the bus engine on the bench, with the board
 * OUT of the console: the RP drives A0-A11 and CE itself and reads D0-D7
 * back. Never run it in the console: it drives the 6507's address lines.
 *
 * From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
 * rp/src/include/benchtest.h at commit 154da13, unchanged.
 */

#ifndef BENCHTEST_H
#define BENCHTEST_H

#include <stdbool.h>
#include <stdint.h>

#include "chancore.h"
#include "romemul.h"

#define BENCH_BANK_GAPS 12
#define BENCH_TRACES 2
#define BENCH_TRACE_SAMPLES 16
#define BENCH_TRACE_LATER 100
#define BENCH_TRANSIENTS 8

// Results, read over SWD (tools/dev/swd.py bench). Cycles are clk_sys cycles
// counted by the core's cycle counter, with the polling loop's granularity.
typedef struct {
  uint32_t runs;          // completed runs
  uint32_t checked;       // lookups checked in the last run
  uint32_t mismatches;    // lookups whose byte never arrived
  uint32_t firstBadAddr;  // the first of them: address, got, wanted
  uint32_t firstBadGot;
  uint32_t firstBadWant;
  uint32_t walkMaxCycles;     // CE held high, the address changing:
  uint32_t walkSumCycles;     //   address set -> right byte on D0-D7
  uint32_t selectMaxCycles;   // CE raised with a new address:
  uint32_t selectSumCycles;   //   CE high -> right byte on D0-D7
  uint32_t releaseMaxCycles;  // CE lowered -> D0-D7 no longer driven
  uint32_t releaseFailures;   // CE low and D0-D7 still driven at timeout
  uint32_t idleDriven;  // D0-D7 driven before the test, CE low (should be 0)
  uint32_t clkSysHz;
  uint32_t walkMaxAddr;  // the address of the slowest walk lookup
  uint32_t walkMaxStep;  // and its place in the walk (0-8191)
  // Bank switching (a build with banks only): a hotspot driven, then after
  // a gap an address whose byte differs between the old and the new bank;
  // for each gap, how many lookups still came from the old bank.
  uint32_t bankGaps;                    // gaps measured (0: no banks)
  uint32_t bankTrials;                  // trials per gap
  uint32_t bankGapNs[BENCH_BANK_GAPS];  // the gap, hotspot -> next address
  uint32_t bankFails[BENCH_BANK_GAPS];  // trials where the switch was late
  uint32_t bankSyncFails;  // re-syncs that failed (the switching is broken)
  // Bus stuffing (a build with stuffing only): D0-D7 pulled up as the
  // 6507's highs; a fetch, then a write cycle to the TIA's mirror ($05B,
  // stuffed) or not ($01B, plain).
  uint32_t stuffChecked;    // stuffed writes (0: no stuffing)
  uint32_t stuffWrong;      // pattern wrong, or a one bit driven
  uint32_t stuffFirstWant;  // the first wrong one: wanted and read
  uint32_t stuffFirstGot;
  uint32_t stuffLowMaxCycles;  // CE low -> the zero bits low
  uint32_t stuffLowSumCycles;
  uint32_t stuffEndMaxCycles;  // CE high again -> the next fetch's byte
  uint32_t stuffPlainDriven;   // plain writes where D0-D7 were driven
  uint32_t stuffDmaLeft;  // the stream's bytes never taken (0 when all were)
  uint32_t stuffFifoAtStart;  // the stuff FIFO's level ~1 us after the start
  uint32_t stuffMirrorMaxCycles;  // the latest the write's address went out
  uint32_t stuffMirrorMaxTrial;   // after CE fell (STALE_NS meant), and when
  // Two stuffed writes traced (trials 0 and BENCH_TRACE_LATER): every
  // sample is cycles since CE fell << 16 | driven D0-D7 << 8 | D0-D7.
  uint32_t stuffTraceWant[BENCH_TRACES];
  uint32_t stuffTrace[BENCH_TRACES][BENCH_TRACE_SAMPLES];
  // The walk's and the selects' timed lookups: those whose byte differs from
  // what D0-D7 already showed (the means are over these).
  uint32_t walkTimed;
  uint32_t selectTimed;
  // Under a DMA load (request 2): 1 when the load channel (endless) was
  // still busy, with no bus error, at the end of the walk and the selects.
  uint32_t dmaLoadWords;
  uint32_t dmaLoadRawStart;  // its write address after the start
  uint32_t dmaLoadRawStop;   // and before the stop; its CTRL then
  uint32_t dmaLoadCtrlStop;
  // Bus stuffing, the address first: the write's address with CE still
  // high, CE falling STALE_NS later.
  uint32_t stuffAddrFirstChecked;
  uint32_t stuffAddrFirstWrong;
  // A transient: CE low on the mirror address for the given time, then the
  // plain write's address; how many of the writes were stuffed (none may).
  uint32_t transientNs[BENCH_TRANSIENTS];
  uint32_t transientFalse[BENCH_TRANSIENTS];
  uint32_t transientTrials;
  // The drive mask (a build with VCSROM_MASK and banks only): a hotspot
  // held with CE high must let go of D0-D7 and stay released.
  uint32_t maskChecked;           // trials (0: no drive mask)
  uint32_t maskDriven;            // released late, or driven again
  uint32_t maskReleaseMaxCycles;  // hotspot set -> D0-D7 released
} BenchResults;

// Slices (a build with VCSROM_SLICES only; tools/dev/swd.py bench reads it
// when the ELF has it). Cycles from the address set to the right byte.
typedef struct {
  uint32_t runs;  // completed runs (0: not measured)
  // Quarters 0-2 showing slices 1-3: the address moved to another quarter,
  // whose byte differs from the previous quarter's slice's (the lookup made
  // with the old base is wrong until the quarter's base arrives).
  uint32_t crossChecked;
  uint32_t crossLate;  // later than the bench's limit (benchtest.c), or never
  uint32_t crossMaxCycles;
  uint32_t crossSumCycles;
  // Switches: from the fixed quarter, a hotspot, a gap, then an address in
  // the quarter switched whose byte differs between the slices.
  uint32_t gaps;
  uint32_t trials;
  uint32_t gapNs[BENCH_BANK_GAPS];
  uint32_t gapLate[BENCH_BANK_GAPS];       // later than the limit, or never
  uint32_t gapMaxCycles[BENCH_BANK_GAPS];  // the slowest that came
  uint32_t syncFails;  // a slice selected with a long gap did not show
  // The drive mask: every hotspot held with CE high.
  uint32_t maskChecked;
  uint32_t maskDriven;  // released late, or driven again
  uint32_t maskReleaseMaxCycles;
  // The first switch whose byte never came: its group, slice, address, the
  // byte wanted and D0-D7 at the timeout, and core 1's slices then
  // (vcsromBanks.current).
  uint32_t failGroup;
  uint32_t failSlice;
  uint32_t failAddr;
  uint32_t failWant;
  uint32_t failGot;
  uint32_t failCurrent;
  uint32_t failCount;
} BenchSlices;

extern volatile BenchSlices vcsromBenchSlices;

// The Superchip (a build with VCSROM_SCHEME_SUPERCHIP only; swd.py bench reads
// it when the ELF has it).
#define BENCH_SC_DATA 6
#define BENCH_SC_TRANSIENTS 5
#define BENCH_SC_SKEWS 3
typedef struct {
  uint32_t runs;  // completed runs (0: not measured)
  // Writes: the 6507's write cycle played by the bench (~840 ns: the
  // address, D0-D7 driven only for its last dataNs, then the next address),
  // every RAM byte; read back through the read port, how many were wrong.
  uint32_t dataGaps;
  uint32_t trials;
  uint32_t dataNs[BENCH_SC_DATA];
  uint32_t dataWrong[BENCH_SC_DATA];
  // Transients: the address through a write-port address for transientNs,
  // nothing driven; how many trials core 1 took as a write.
  uint32_t transients;
  uint32_t transientTrials;
  uint32_t transientNs[BENCH_SC_TRANSIENTS];
  uint32_t transientWrites[BENCH_SC_TRANSIENTS];
  // The write port never driven: every write-port address held with CE high.
  uint32_t maskChecked;
  uint32_t maskDriven;  // released late, or driven again
  uint32_t maskReleaseMaxCycles;
  // Core 1's counts at the end of the run (vcsromSuperchip).
  uint32_t writes;
  uint32_t rejects;
  // Skewed writes (the address lines settle at different instants): another
  // write-port address for skewNs first, then the write's for the rest of
  // the cycle; how many writes read back wrong, and how many of the other
  // bytes changed.
  uint32_t skews;
  uint32_t skewTrials;
  uint32_t skewNs[BENCH_SC_SKEWS];
  uint32_t skewWrong[BENCH_SC_SKEWS];
  uint32_t skewCorrupt[BENCH_SC_SKEWS];
} BenchSuperchip;

extern volatile BenchSuperchip vcsromBenchSuperchip;

// 3F (a build with VCSROM_SCHEME_VALUE only): the bench plays the 6507's
// write of a slice number to $03F with CE low (D0-D7 forced through the
// pads' overrides): another address for the cycle's first 300 ns (the lines
// settling), then $03F with another slice's number on D0-D7 (the bus still
// holding the previous byte) and the target's only for the cycle's last
// dataNs; then an address in the switched half whose byte differs between
// the slices. Code in the fixed half (the games' switches run there): the
// fetch before the write there, and one fetch there after it (a 6507
// fetches the next opcode after a store). Code in the switched half
// switching it (fromSwitched): the fetch before the write next to that
// address, which comes straight after the write.
#define BENCH_TIGER_CASES 4
typedef struct {
  uint32_t runs;  // completed runs (0: not measured)
  uint32_t trials;
  uint32_t gapNs[BENCH_TIGER_CASES];   // the write's end -> that address
  uint32_t dataNs[BENCH_TIGER_CASES];  // the target's number on D0-D7
  uint32_t fromSwitched[BENCH_TIGER_CASES];
  uint32_t late[BENCH_TIGER_CASES];  // its byte over 400 ns after, or never
  uint32_t maxCycles[BENCH_TIGER_CASES];  // the slowest that came
  uint32_t switches;                      // core 1's at the end (vcsromBanks)
  uint32_t strays;
  uint32_t forceMaxCycles;  // the bench's forcing: called -> on the pins
  // The switches whose byte never came: core 1's slice then was the other
  // slice's number (the target missed) or neither (a mix of the two).
  uint32_t failStale[BENCH_TIGER_CASES];
  uint32_t failMixed[BENCH_TIGER_CASES];
  // Trials where the target's number was not on the pins at the cycle's end
  // (the bench's forcing late), and how many of the failures they were.
  uint32_t notLanded[BENCH_TIGER_CASES];
  uint32_t failNotLanded[BENCH_TIGER_CASES];
  // One trial of each case traced: D0-D7 at each change after the address
  // (cycles since << 8 | D0-D7), with the old slice's byte and the new.
  uint32_t traceOld[BENCH_TIGER_CASES];
  uint32_t traceWant[BENCH_TIGER_CASES];
  uint32_t trace[BENCH_TIGER_CASES][BENCH_TRACE_SAMPLES];
} BenchTiger;

extern volatile BenchTiger vcsromBenchTiger;

// FE (a build with VCSROM_SCHEME_NEXT only): the bench plays the 6507's JSR
// and RTS at the top of the stack, each switching to the other bank. JSR:
// the pushes to $01FF and $01FE (CE low), the fetch of the target's high
// byte (an address whose byte's D5 picks the bank), then an address whose
// byte tells the banks apart. RTS: the pulls from $01FE and $01FF (CE low,
// D5 forced the cycle's last 200 ns as the RIOT drives it), then that
// address (the 6507 makes a dummy read first: stricter). A JSR with the
// stack at $FE: a dummy read of $01FE (D5 forced to the other bank), its
// high byte pushed there (D5 picks the bank, as Stella), the low byte
// pushed to $01FD (D5 the other bank again), then that address. Cycles
// from that address to the new bank's byte.
#define BENCH_FE_CASES 3  // JSR, RTS, JSR with the stack at $FE
typedef struct {
  uint32_t runs;  // completed runs (0: not measured)
  uint32_t trials;
  uint32_t late[BENCH_FE_CASES];       // the byte over 400 ns after, or never
  uint32_t never[BENCH_FE_CASES];      // of them, never
  uint32_t maxCycles[BENCH_FE_CASES];  // the slowest that came
  uint32_t sumCycles[BENCH_FE_CASES];  // over those that came
  uint32_t switches;                   // core 1's at the end (vcsromBanks)
  uint32_t strays;
  uint32_t forceMaxCycles;  // the bench's forcing of D5: called -> the pin
} BenchFe;

extern volatile BenchFe vcsromBenchFe;

// DPC+ (a build with VCSROM_SCHEME_DPC only): the bench plays the 6507's
// writes of DFxLOW and DFxHI (D0-D7 driven the cycle's last 200 ns), then
// reads the fetcher DPC_BENCH_READS times at a pace: every 4 cycles (`lda
// DFxDATA`, its three fetches between), every 2 (a fast fetch's `lda #`),
// and the first read 3 cycles after the DFxHI write. Each read's byte
// against the board's display RAM.
#define BENCH_DPC_CASES 2  // every 4 cycles, every 2
#define BENCH_DPC_SKEWS 3  // 100, 200, 300 ns
typedef struct {
  uint32_t runs;    // completed runs (0: not measured)
  uint32_t trials;  // pointer sets a case
  uint32_t reads[BENCH_DPC_CASES];
  uint32_t wrong[BENCH_DPC_CASES];      // never right
  uint32_t late[BENCH_DPC_CASES];       // right over 300 ns after the address
  uint32_t maxCycles[BENCH_DPC_CASES];  // the slowest right one
  uint32_t sumCycles[BENCH_DPC_CASES];
  uint32_t firstWrong;       // the first wrong read: fetcher << 24 | counter <<
                             // 8 | the byte seen
  uint32_t refillMaxCycles;  // the DFxHI write's end -> the entry refilled
  // The race on each read (the every-4-cycles case): the read's address ->
  // its entry overwritten with the next byte, the earliest; and that minus
  // when the read's byte showed on the pins, the least (a margin: the
  // lookup must read the entry before core 1 refills it).
  uint32_t refillEarliestCycles;
  int32_t raceMarginCycles;
  // DFxWRITE and DFxPUSH: fetcher A writes 4 bytes where B already points,
  // B reads them back, A pushes 2 below, C reads those: bytes wrong.
  uint32_t writeTrials;
  uint32_t writeWrong;
  // Skewed writes (the 6507's lines settling): DFxLOW and DFxHI each
  // through another fetcher's DFxWRITE for skewNs first; the reads after
  // wrong, and the other fetcher's display byte changed (a transient taken
  // as a write).
  uint32_t skewTrials;
  uint32_t skewNs[BENCH_DPC_SKEWS];
  uint32_t skewWrong[BENCH_DPC_SKEWS];
  uint32_t skewCorrupt[BENCH_DPC_SKEWS];
  uint32_t coreReads;  // core 1's at the end (vcsromDpc)
  uint32_t coreWrites;
  uint32_t coreIgnored;
  uint32_t coreRejects;
  uint32_t coreRejectAddr;    // the last stay rejected: its pins (A0-A11, CE)
  uint32_t coreRejectCycles;  // and how long core 1 saw it
} BenchDpc;

extern volatile BenchDpc vcsromBenchDpc;

// The command channel (a build with VCSROM_CHANNEL only): the bench is the
// host. It reads the seed off the reply page through the bus, sends each
// frame as the 6507's reads of the command page (a byte: its address held
// `stay` of a bus cycle, then the three fetches of the next `lda $FDxx`, a
// cycle each, the NTSC 838 ns), polls the channel itself (it holds core 0),
// and reads the reply back through the bus: the token, the seed moved, the
// size and every byte. Echo commands of every size and byte value.
#define BENCH_CHAN_STAYS 5       // 838, 600, 500, 400, 300 ns on the page
#define BENCH_CHAN_SKEWS 4       // 100-400 ns on another byte of the page first
#define BENCH_CHAN_TRANSIENTS 8  // 50-400 ns through the page, from outside it
#define BENCH_CHAN_CHECK_HELLO 1U     // the build ID back
#define BENCH_CHAN_CHECK_LOG 2U       // one-way: the log's bytes, no answer
#define BENCH_CHAN_CHECK_SUM 4U       // a bad checksum: counted, no answer
#define BENCH_CHAN_CHECK_GAP 8U       // a frame cut by a gap: counted, the next
#define BENCH_CHAN_CHECK_UNKNOWN 16U  // answered with no data, counted
typedef struct {
  uint32_t runs;      // completed runs (0: not measured)
  uint32_t commands;  // echo commands a case
  uint32_t stayNs[BENCH_CHAN_STAYS];
  uint32_t stayWrong[BENCH_CHAN_STAYS];  // no answer, or a byte of it wrong
  uint32_t skewNs[BENCH_CHAN_SKEWS];
  uint32_t skewWrong[BENCH_CHAN_SKEWS];
  uint32_t transientTrials;
  uint32_t transientNs[BENCH_CHAN_TRANSIENTS];
  uint32_t transientTaken[BENCH_CHAN_TRANSIENTS];  // bytes captured
  // The 838 ns case: the checksum's read -> the token on the pins (the
  // capture, the poll, the reply written, the bench's re-reads).
  uint32_t answerMaxCycles;
  uint32_t answerSumCycles;
  uint32_t answerCount;
  // The first wrong command: its case (stays, then skews), its number, the
  // reply's offset (0xFF: no answer), the byte seen and the byte wanted.
  uint32_t firstWrongCase;
  uint32_t firstWrongCommand;
  uint32_t firstWrongOffset;
  uint32_t firstWrongGot;
  uint32_t firstWrongWant;
  uint32_t checksPassed;  // BENCH_CHAN_CHECK_* bits
  ChancoreStats core;     // the channel's counters at the end
} BenchChannel;

extern volatile BenchChannel vcsromBenchChannel;

// The input windows (a build with VCSROM_INPUT): the 6507's frame of reads
// played, SWCHA, FIRE, SWCHB then FRAME, a bus cycle each with the next
// read's fetches between, every SWCHA and SWCHB value and every fire pair.
#define BENCH_INPUT_WINDOWS 4  // the input pages, FRAME's first
typedef struct {
  uint32_t runs;    // completed runs (0: not measured)
  uint32_t frames;  // frames played a run
  uint32_t wrong;   // frames whose published set was not the one sent
  // The first wrong frame: its number, the set published and the one sent
  // (SWCHA | FIRE << 8 | SWCHB << 16 | FRAME << 24).
  uint32_t firstWrongFrame;
  uint32_t firstWrongGot;
  uint32_t firstWrongWant;
  uint32_t sets;                        // sets published, gained
  uint32_t reads[BENCH_INPUT_WINDOWS];  // window reads taken, gained
  uint32_t partial;                     // FRAMEs without the three, gained
  uint32_t missedFrames;                // frames skipped, gained
} BenchInput;

extern volatile BenchInput vcsromBenchInput;

// The command channel is up (channel_start): the test then sends commands.
void bench_setChannel(bool enabled);

// The engine serves slices (banks_start with a scheme with quarters): the
// test then measures the quarters and the slice switches too.
void bench_setSlices(bool enabled);

// Write 1 over SWD to run once, 2 to run it under a DMA load.
extern volatile uint32_t vcsromBenchRequest;
extern volatile BenchResults vcsromBench;

// Run the test when SWD asked for it; call from the main loop.
void bench_poll(const RomemulEntry* rom);

// The ROM has `count` banks of 4 KB after `rom`, switched by reading the
// build's scheme's hotspots (banks.c; benchtest.c's BANK_HOTSPOT): the test
// then also measures the switch.
void bench_setBanks(uint32_t count);

// The engine stuffs (romemul_stuffStart): the test then also checks it.
void bench_setStuffing(bool enabled);

#if defined(VCSROM_PAGEWORK) && (VCSROM_PAGEWORK != 0)
// The paced trigger (a build with the page work, banks.h). On the bench
// nothing reads a hotspot, so the board reads bank 0's itself once a
// period: core 1 switches to bank 0 and runs the page work while core 0
// does whatever the host does. A0-A11 are held by SIO at the hotspot with
// one bit cleared, CE high, and that bit's line is given to its PWM slice:
// low between pulses, high for about a bus cycle once a period. Hardware
// alone, so it keeps time with interrupts masked and both cores busy. As
// the test: only with the board OUT of the console.
//
// Write the period in microseconds to vcsromBenchTrigger over SWD (0 stops
// it); bench_poll starts and stops it. Off at every boot; a test run stops
// it first. The counts at the start and the stop tell whether every pulse
// was a switch and a run of the work.
typedef struct {
  uint32_t periodUs;      // the period asked for while it runs (0: stopped)
  uint32_t periodCycles;  // the period made, in clk_sys cycles
  uint32_t pulseCycles;   // the hotspot's stay, in clk_sys cycles
  uint32_t clkSysHz;
  uint32_t hotspot;          // A0-A11 during the pulse: bank 0's hotspot
  uint32_t rest;             // A0-A11 between pulses
  uint32_t startedAtUs;      // time_us_32() at the start
  uint32_t stoppedAtUs;      // and at the stop
  uint32_t switchesAtStart;  // vcsromBanks.switches at the start
  uint32_t switchesAtStop;   // and at the stop
  uint32_t callsAtStart;     // vcsromPageWork.calls at the start
  uint32_t callsAtStop;      // and at the stop
  uint32_t refused;          // starts refused: no banks, no rest address
} BenchTrigger;

extern volatile uint32_t vcsromBenchTrigger;
extern volatile BenchTrigger vcsromBenchTriggerState;
#endif

#if defined(VCSROM_HANDOVER) && (VCSROM_HANDOVER != 0)
// The hand-over's pulses (a build with the hand-over, handover.h). On the
// bench no 6507 reads the trigger, so the board reads it itself. A0-A11 are
// held by SIO at the trigger's address with one bit cleared, CE high, and
// that bit's line is given to its PWM slice, which makes the address the
// trigger's for a set time once a period. The slice counts clk_sys cycles
// (4.17 ns at 240 MHz), so the pulse's width is the stay a watch is given:
// swept, it measures the stay handover_waitTrigger really asks for. As the
// test: only with the board OUT of the console.
//
// Write the width in nanoseconds to vcsromBenchHandover over SWD (0 stops
// the pulses); bench_poll starts and stops them. Off at every boot; a test
// run stops them first. Then write a count to vcsromBenchHandoverWatch:
// bench_poll calls handover_waitTrigger that many times and counts those
// that saw the trigger. With the pulses running, a hand-over asked of the
// build (main.c) finds its trigger; the reboot ends them.
typedef struct {
  uint32_t widthNs;       // the width asked for while they run (0: stopped)
  uint32_t pulseCycles;   // the width made, in clk_sys cycles
  uint32_t periodCycles;  // the period, in clk_sys cycles
  uint32_t clkSysHz;
  uint32_t rest;     // A0-A11 between pulses
  uint32_t line;     // the address line pulsed (4: A4)
  uint32_t watches;  // the last counted run: watches made
  uint32_t taken;    // and those that saw the trigger
  uint32_t runs;     // counted runs since boot
  uint32_t refused;  // starts refused: a width the slice cannot make
} BenchHandover;

extern volatile uint32_t vcsromBenchHandover;
extern volatile uint32_t vcsromBenchHandoverWatch;
extern volatile BenchHandover vcsromBenchHandoverState;
#endif

#endif  // BENCHTEST_H

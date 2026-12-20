// Copied from vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator),
// rp/src/boards/include/boards/sidecartridge_vcs_16mb_rp2350b.h at commit e8574f6, unchanged.
// Keep it in step with that file: a change to the board's pins is made there first.

// clang-format off
// SidecarTridge for the Atari 2600 VCS: RP2350B GPIO pin map
// Schematic: ATARI2600-MULTIDEVICE-PROTO, rev 1.0 (2026-07-29)
// ---------------------------------------------------------------------------
// The cartridge port carries A0-A12, D0-D7, +5 V and GND: no R/W, no clock,
// no reset. A12 is the cartridge select, wired as CE (active high). There is
// no buffer or level shifter: the RP's pins sit directly on the 5 V bus.
// A0 is on GPIO 6, so the 12 address bits read from GPIO 6-17 are the byte
// offset into the 4 KB ROM itself.
// ---------------------------------------------------------------------------
// GPIO  | Signal        | Dir | Owner | Notes
// ------+---------------+-----+-------+-------------------------------------
// 0     | --            | --  | --    | not used externally (no PSRAM)
// 1     | SELECT        | in  | SIO   | button to 3V3: needs a pull-down
// 2     | UART0 TX      | out | UART  | debug console
// 3     | UART0 RX      | in  | UART  | debug console
// 4     | EMUL LED      | out | SIO   |
// 5     | VOL LED       | out | SIO   |
// 6-17  | A0-A11        | in  | PIO0  | address, byte offset into the ROM
// 18-20 | --            | --  | --    | not used
// 21    | PMOD          | --  | --    | PMOD pin 1
// 22    | SELECT_UP     | in  | SIO   | button to 3V3: needs a pull-down
// 23    | W_ON          | out | CYW43 | the radio's power (WL_REG_ON)
// 24    | W_MOSI        | i/o | CYW43 | the radio's gSPI data in and out,
//       |               |     |       | and its host-wake IRQ (--md)
// 25    | W_CS          | out | CYW43 | the radio's chip select (--md)
// 26    | SPI1_SCK      | out | SPI1  | microSD (--md)
// 27    | SPI1_MOSI     | out | SPI1  | microSD (--md)
// 28    | SPI1_MISO     | in  | SPI1  | microSD (--md)
// 29    | W_CLK         | out | CYW43 | the radio's gSPI clock (--md)
// 30    | CE (port A12) | in  | PIO   | active high; pad pull-down so it
//       |               |     |       | reads low while the console is off
// 31    | SELECT_DOWN   | in  | SIO   | button to 3V3: needs a pull-down
// 32-39 | D0-D7         | out | PIO1  | driven only while CE is high,
//       |               |     |       | high-Z otherwise
// 40    | PMOD          | --  | --    | PMOD pin 3 (ADC0)
// 41    | SPI1_CS       | out | SIO   | microSD chip select (--md); not on
//       |               |     |       | the PMOD
// 42-47 | PMOD          | --  | --    | PMOD pins (ADC2-ADC7)
// ---------------------------------------------------------------------------
// SWD is on the dedicated SWCLK/SWDIO pins. The SELECT button sits on the
// module connector's pin 71, which the sheet's GPIO list leaves out: GPIO 1
// by the module's order (67-72 are GPIO 5 down to 0), and a press read high
// there and nowhere else. The three buttons have no resistor to ground: the
// pad's pull-down holds each low until pressed. The radio is an RM2 (CYW43439) on the
// Pico W's pins; it is powered through the R_SWITCH jumper. The data pins are
// above GPIO 31: the PIO that drives them works in the GPIO 16-47 window
// (pio_set_gpio_base). Keep this table in sync whenever a GPIO assignment
// below changes; the clang-format guard keeps format-on-save from reflowing
// it.
// clang-format on

#ifndef _BOARDS_SIDECARTRIDGE_VCS_16MB_RP2350B_H
#define _BOARDS_SIDECARTRIDGE_VCS_16MB_RP2350B_H

// For board detection
#define SIDECARTRIDGE_VCS_16MB_RP2350B

// RP2350B: the QFN-80 package, 48 GPIOs.
#define PICO_RP2350A 0

// --- UART ---
#ifndef PICO_DEFAULT_UART
#define PICO_DEFAULT_UART 0
#endif

#ifndef PICO_DEFAULT_UART_TX_PIN
#define PICO_DEFAULT_UART_TX_PIN 2
#endif

#ifndef PICO_DEFAULT_UART_RX_PIN
#define PICO_DEFAULT_UART_RX_PIN 3
#endif

// --- LEDs ---
#define EMUL_LED_GPIO 4
#define VOL_LED_GPIO 5

// --- Cartridge bus ---
#define ADDR_GPIO_BASE 6    // A0
#define ADDR_PIN_COUNT 12   // A0-A11: 4 KB
#define CE_GPIO 30          // the port's A12, active high
#define DATA_GPIO_BASE 32   // D0
#define DATA_PIN_COUNT 8    // D0-D7

// --- Buttons (to 3V3 when pressed) ---
#define SELECT_GPIO 1
#define SELECT_UP_GPIO 22
#define SELECT_DOWN_GPIO 31

// --- Clock ---
// 240 MHz from the SDK's runtime init, so the clock is final before main()
// starts the bus engine (changing it later drops clk_sys to 12 MHz while the
// PLL relocks). PLL: 12 MHz x 120 = 1440 MHz VCO, / 6 / 1. The core stays at
// the power-on 1.10 V, the voltage the sidecartos boards run 240 MHz on. The
// engine's lookup takes about 38 cycles, so the clock sets its latency.
#define SYS_CLK_HZ 240000000
#define PLL_SYS_VCO_FREQ_HZ 1440000000
#define PLL_SYS_POSTDIV1 6
#define PLL_SYS_POSTDIV2 1

// --- FLASH ---
#define PICO_BOOT_STAGE2_CHOOSE_W25Q080 1

#ifndef PICO_FLASH_SIZE_BYTES
#define PICO_FLASH_SIZE_BYTES (16 * 1024 * 1024)
#endif

// The crystal's startup count, in units of 47 x 256 of its edges (~1 ms at
// 12 MHz). Every boot waits it before serving. On a power-on the crystal is
// silent for ~3.4-3.7 ms after it is enabled, then gives wrong edges (up to
// ~20 MHz, easing) for ~1 ms, and the counter counts those too: in the
// console a count of 1 expired before the crystal was right; 3 leaves ~1.8
// ms after it (the boot trace, VCSROM_BOOT_TRACE). The SDK's default, 6,
// cost 3 ms more on every boot. boot2_xosc.S enables the crystal with this
// count at the image's entry, before crt0.
#define PICO_XOSC_STARTUP_DELAY_MULTIPLIER 3

// --- The radio (CYW43439 on an RM2 module), the --md build's ---
// The Pico W's pins, as pico-sdk's pimoroni_pico_plus2_w_rp2350.h (RP2350B,
// the same module on the same GPIOs). The module's own GPIOs are not wired
// (no radio LED, no VBUS sense), so CYW43_WL_GPIO_LED_PIN and _VBUS_PIN stay
// undefined.
pico_board_cmake_set(PICO_CYW43_SUPPORTED, 1)
#ifndef CYW43_DEFAULT_PIN_WL_REG_ON
#define CYW43_DEFAULT_PIN_WL_REG_ON 23
#endif
#ifndef CYW43_DEFAULT_PIN_WL_DATA_OUT
#define CYW43_DEFAULT_PIN_WL_DATA_OUT 24
#endif
#ifndef CYW43_DEFAULT_PIN_WL_DATA_IN
#define CYW43_DEFAULT_PIN_WL_DATA_IN 24
#endif
#ifndef CYW43_DEFAULT_PIN_WL_HOST_WAKE
#define CYW43_DEFAULT_PIN_WL_HOST_WAKE 24
#endif
#ifndef CYW43_DEFAULT_PIN_WL_CLOCK
#define CYW43_DEFAULT_PIN_WL_CLOCK 29
#endif
#ifndef CYW43_DEFAULT_PIN_WL_CS
#define CYW43_DEFAULT_PIN_WL_CS 25u
#endif
#ifndef CYW43_WL_GPIO_COUNT
#define CYW43_WL_GPIO_COUNT 3
#endif
// The gSPI clock is the PIO's: 2 cycles a bit, so 240 MHz / 4 / 2 = 30 MHz,
// about the Pico W's (125 MHz / 2 / 2: 31.25 MHz; the SDK's default divider
// of 2 gives 60 MHz here; the CYW43439 is rated 50 MHz).
#ifndef CYW43_PIO_CLOCK_DIV_INT
#define CYW43_PIO_CLOCK_DIV_INT 4
#endif

// --- The microSD (SPI mode), the --md build's ---
#define SD_SPI_INSTANCE spi1
#define SD_SCK_GPIO 26
#define SD_MOSI_GPIO 27
#define SD_MISO_GPIO 28
#define SD_CS_GPIO 41

// --- PMOD (expansion): GPIO 21, 40, 42-47 (ADC0, ADC2-7) ---
#define PMOD_GPIO_COUNT 8

// --- RP2350 B2 Variant Support ---
#ifndef PICO_RP2350_B2_SUPPORTED
#define PICO_RP2350_B2_SUPPORTED 1
#endif

#endif  // _BOARDS_SIDECARTRIDGE_VCS_16MB_RP2350B_H

cmake_minimum_required(VERSION 3.26)

# The app's firmware for the SidecarTridge Multi-device for Atari 2600
# (RP2350B), started by Booster: linked at 0x10000000 (the app slot), with a
# boot stage 2 that starts the crystal at the image's entry, and the power-on
# check first in main(), then the ROM served before anything else by the bus
# engine (romemul.pio, romemul.c: two state machines and a DMA chain, no CPU
# on a byte's path). Beside it: a heartbeat for the tools, the EMUL LED, the
# bench's tests (benchtest.c), the build ID in flash and, in a debug build,
# the debug console.
#
# From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
# rp/src/CMakeLists.txt at commit e8574f6. Changed: the project is `rp`, as in
# the Atari ST's templates; cut: every build option but DEBUG_MODE (the ROMs,
# the screens, the schemes, the peripherals). Added: the app's UUID (the Atari ST's templates'
# APP_UUID_KEY), the power-on check and the boot stage 2 the way
# rp2350-booster-bootloader's tools/dev/testapp/CMakeLists.txt builds them
# (commit 02e77eb).

# compile_commands.json for clang-tidy (tools/dev/tidy.sh) and the editor.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Release builds have no console; debug builds print through UART0.
if(DEFINED ENV{DEBUG_MODE})
    set(_DEBUG $ENV{DEBUG_MODE})
else()
    set(_DEBUG 0)
endif()

# VCSROM_BOOT_TRACE=1 or 2 (env): the boot's steps stamped and the crystal
# sampled while it starts (boottrace.c, tools/dev/boottrace.py); 2 opens the
# crystal's gate at once, with the SDK's boot stage 2 (+boottrace,
# +boottrace2).
set(_BOOT_TRACE 0)
if(DEFINED ENV{VCSROM_BOOT_TRACE} AND NOT "$ENV{VCSROM_BOOT_TRACE}" STREQUAL "0")
    set(_BOOT_TRACE "$ENV{VCSROM_BOOT_TRACE}")
    if(NOT _BOOT_TRACE MATCHES "^[12]$")
        message(FATAL_ERROR "VCSROM_BOOT_TRACE must be 1 or 2")
    endif()
endif()

set(PICO_PLATFORM rp2350)
if(NOT DEFINED PICO_BOARD)
    if(DEFINED ENV{PICO_BOARD})
        set(PICO_BOARD $ENV{PICO_BOARD})
    else()
        set(PICO_BOARD sidecartridge_vcs_16mb_rp2350b)
    endif()
endif()

# The board header lives in this repository.
list(APPEND PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/boards/include/boards)

if(NOT DEFINED ENV{PICO_SDK_PATH})
    set(ENV{PICO_SDK_PATH} ${CMAKE_CURRENT_LIST_DIR}/../../pico-sdk)
endif()
message(STATUS "PICO_SDK_PATH: $ENV{PICO_SDK_PATH}")

include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(rp C CXX ASM)
set(CMAKE_C_STANDARD 11)

# A failed allocation returns NULL in place of a panic: FatFs answers with an
# error. Before pico_sdk_init(), as the SDK's own malloc.c is built with it.
add_compile_definitions(PICO_MALLOC_PANIC=0)

pico_sdk_init()

add_executable(${PROJECT_NAME}
        main.c
        demos.c
        menu.c
        joystick.c
        poweron.c
        romemul.c
        banks.c
        banksdemo.c
        benchtest.c
        startup.c
        frame.c
        channel.c
        chancore.c
        commands.c
        commanddemo.c
        input.c
        inputdemo.c
        inputtest.c
        buttons.c
        select.c
        factoryreset.c
        handover.c
        keptword.c
        tvsetting.c
        text.c
        textdemo.c
        textpage.c
        textpagedemo.c
        stream.c
        textstreamdemo.c
        bmpcode.c
        bitmap.c
        bitmapdemo.c
        txtgen.c
        fbconv.c
        fb.c
        fbdemo.c
        digits.c
        digitsdemo.c
        effect.c
        effectdemo.c
        sample.c
        sampledemo.c
        snake.c
        settings/settings.c
        appsettings.c
        settingsdemo.c
        leds.c
        ledsdemo.c
        budget.c
        balls.c
        budgetdemo.c
        sdcard.c
        hw_config.c
        cardtext.c
        carddemo.c
        wifi.c
        radiodemo.c
        fetch.c
        urlparse.c
        httphdr.c
        mbedtls_ms_time.c
        netdemo.c
        pmod.c
        pmoddemo.c
)
# The hand-over (handover.h): the bench's pulses for it (benchtest.c) are a
# PWM slice's; the change of image is a reboot through the watchdog.
target_compile_definitions(${PROJECT_NAME} PRIVATE VCSROM_HANDOVER=1 VCSROM_CHANNEL=1
        VCSROM_INPUT=1 VCSROM_PAGEWORK=1)
# SELECT held this long is a factory reset (select.h), as on the Atari ST.
target_compile_definitions(${PROJECT_NAME} PRIVATE BUTTONS_LONG_MS=10000)
# Core 0's stack: 16 KB at the top of the main RAM, as an encrypted connection
# goes past the SDK's 4 KB of scratch RAM (docs/network.md). Core 1's keeps its
# own 4 KB there. The heap ends where core 0's stack begins.
pico_set_linker_script_var(${PROJECT_NAME} RAM_LENGTH 496k)
pico_set_linker_script_var(${PROJECT_NAME} SCRATCH_Y_ORIGIN 0x2007C000)
pico_set_linker_script_var(${PROJECT_NAME} SCRATCH_Y_LENGTH 16k)
target_compile_definitions(${PROJECT_NAME} PRIVATE PICO_STACK_SIZE=0x4000
        PICO_CORE1_STACK_SIZE=0x1000)
pico_generate_pio_header(${PROJECT_NAME} ${CMAKE_CURRENT_LIST_DIR}/romemul.pio)
if(_BOOT_TRACE)
    target_sources(${PROJECT_NAME} PRIVATE boottrace.c)
    target_compile_definitions(${PROJECT_NAME} PRIVATE
            VCSROM_BOOT_TRACE=${_BOOT_TRACE})
endif()

# The app's UUID: what Booster selects it by (the power-on check) and what its
# descriptor names. APP_UUID_KEY from the environment (build.sh passes it), the
# developer API's DEV APP by default, as the Atari ST's templates do.
if(DEFINED ENV{APP_UUID_KEY} AND NOT "$ENV{APP_UUID_KEY}" STREQUAL "")
    set(APP_UUID_KEY $ENV{APP_UUID_KEY})
else()
    set(APP_UUID_KEY 44444444-4444-4444-8444-444444444444)
endif()
if(NOT APP_UUID_KEY MATCHES "^[0-9a-f]+-[0-9a-f]+-[0-9a-f]+-[0-9a-f]+-[0-9a-f]+$")
    message(FATAL_ERROR "APP_UUID_KEY is not a lower-case UUID: ${APP_UUID_KEY}")
endif()
string(LENGTH "${APP_UUID_KEY}" _UUID_LENGTH)
if(NOT _UUID_LENGTH EQUAL 36)
    message(FATAL_ERROR "APP_UUID_KEY is not 36 characters: ${APP_UUID_KEY}")
endif()
target_compile_definitions(${PROJECT_NAME} PRIVATE
        CURRENT_APP_UUID_KEY="${APP_UUID_KEY}")

# The boot stage 2 starts the crystal at the image's entry and restores XIP
# after a flash write (boot2_xosc.S, Booster's). crt0 runs it first when
# PICO_EMBED_XIP_SETUP is 1. With the boot trace it also stamps the image's
# entry; not with mode 2, which sets the crystal's startup count itself to
# watch it start.
if(NOT _BOOT_TRACE STREQUAL "2")
    pico_define_boot_stage2(rp_boot2 ${CMAKE_CURRENT_LIST_DIR}/boot2_xosc.S)
    target_include_directories(rp_boot2 PRIVATE
            $ENV{PICO_SDK_PATH}/src/rp2_common/boot_bootrom_headers/include)
    if(_BOOT_TRACE)
        target_compile_definitions(rp_boot2 PRIVATE BRINGUP_BOOT_TRACE=1)
    endif()
    pico_set_boot_stage2(${PROJECT_NAME} rp_boot2)
    target_compile_definitions(${PROJECT_NAME} PRIVATE PICO_EMBED_XIP_SETUP=1)
endif()

target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_LIST_DIR})

# The microSD card (docs/microsd.md): fatfs-sdk's driver and FatFs, as they
# are. ff/ goes first, so that its ffconf.h is the one that FatFs takes; the
# files taken from the siblings include their headers by name (include/).
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../fatfs-sdk/src fatfs-sdk)
target_include_directories(${PROJECT_NAME} BEFORE PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/ff)
target_include_directories(${PROJECT_NAME} PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/include)
target_link_libraries(${PROJECT_NAME} PRIVATE
        no-OS-FatFS-SD-SDIO-SPI-RPi-Pico)

# The radio (docs/radio.md): the SDK's driver and lwIP, which run only from
# wifi_poll(), with lwipopts.h beside this file. The driver reads the radio's
# firmware from Booster's copy in flash, and the image carries none.
target_compile_definitions(${PROJECT_NAME} PRIVATE
        CYW43_CHIPSET_FIRMWARE_INCLUDE_FILE="cyw43_shared_firmware.h")
target_link_libraries(${PROJECT_NAME} PRIVATE
        pico_cyw43_arch_lwip_poll)

# The network's files (docs/network.md): lwIP's http client, and mbedTLS for
# https, with mbedtls_config.h beside this file. Its tables stay in flash: 8 KB
# less to clear before the app serves.
target_compile_definitions(${PROJECT_NAME} PRIVATE MBEDTLS_AES_ROM_TABLES)
target_link_libraries(${PROJECT_NAME} PRIVATE
        pico_lwip_http
        pico_lwip_mbedtls
        pico_mbedtls)

target_link_libraries(${PROJECT_NAME} PRIVATE
        pico_stdlib
        pico_multicore
        hardware_flash
        hardware_watchdog
        hardware_pio
        hardware_dma
        hardware_pwm
        hardware_adc
)

pico_add_extra_outputs(${PROJECT_NAME})

# Version and date, from the environment, or version.txt and the configure
# time.
set(RELEASE_VERSION $ENV{RELEASE_VERSION})
set(RELEASE_DATE $ENV{RELEASE_DATE})
if(NOT RELEASE_VERSION)
    file(STRINGS ${CMAKE_CURRENT_LIST_DIR}/../../version.txt RELEASE_VERSION LIMIT_COUNT 1)
    string(STRIP "${RELEASE_VERSION}" RELEASE_VERSION)
endif()
if(NOT RELEASE_DATE)
    string(TIMESTAMP RELEASE_DATE "%Y-%m-%d %H:%M:%S")
endif()
target_compile_definitions(${PROJECT_NAME} PRIVATE
        RELEASE_VERSION="${RELEASE_VERSION}"
        RELEASE_DATE="${RELEASE_DATE}"
        _DEBUG=${_DEBUG})

# No USB: nothing may delay serving the ROM at boot, once the app serves one.
# The debug console runs at 921,600 baud, as in the sibling firmwares;
# tools/dev/console.py reads it.
pico_enable_stdio_usb(${PROJECT_NAME} 0)
if(${_DEBUG} STREQUAL "0")
    pico_enable_stdio_uart(${PROJECT_NAME} 0)
else()
    pico_enable_stdio_uart(${PROJECT_NAME} 1)
    target_compile_definitions(${PROJECT_NAME} PRIVATE
            PICO_DEFAULT_UART_BAUD_RATE=921600)
endif()

# Build ID: build_id.h and build_id.c (RELEASE_BUILD_ID and the
# release_build_id symbol in flash) are regenerated on every build by
# cmake/build_id.cmake and rewritten only when the ID changes. The symbol is
# kept through --gc-sections so tools/dev/swd.py can read it over SWD; the ELF
# keeps its symbol table, which never reaches the .uf2.
set(BUILD_ID_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated/build_id)
add_custom_target(build_id
    COMMAND ${CMAKE_COMMAND} -DREPO_DIR=${CMAKE_CURRENT_LIST_DIR}/../..
            -DOUT_DIR=${BUILD_ID_DIR} -DDEBUG_BUILD=${_DEBUG}
            -DBOOT_TRACE_BUILD=${_BOOT_TRACE}
            -P ${CMAKE_CURRENT_LIST_DIR}/../../cmake/build_id.cmake
    BYPRODUCTS ${BUILD_ID_DIR}/build_id.h ${BUILD_ID_DIR}/build_id.c
    COMMENT "Checking the build ID")
add_dependencies(${PROJECT_NAME} build_id)
target_sources(${PROJECT_NAME} PRIVATE ${BUILD_ID_DIR}/build_id.c)
set_source_files_properties(${BUILD_ID_DIR}/build_id.c PROPERTIES GENERATED TRUE)
target_include_directories(${PROJECT_NAME} PRIVATE ${BUILD_ID_DIR})
target_link_options(${PROJECT_NAME} PRIVATE "-Wl,--undefined=release_build_id")

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -ffunction-sections -fdata-sections")

message(STATUS "PICO_BOARD: ${PICO_BOARD}")
message(STATUS "RELEASE_VERSION: ${RELEASE_VERSION} (${RELEASE_DATE})")
message(STATUS "DEBUG_MODE: ${_DEBUG}")
message(STATUS "APP_UUID_KEY: ${APP_UUID_KEY}")

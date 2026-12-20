cmake_minimum_required(VERSION 3.26)

# The app's firmware for the SidecarTridge Multi-device for Atari 2600
# (RP2350B). For now a minimal firmware that touches no cartridge bus pin:
# a heartbeat for the tools, the EMUL LED blinking, the build ID in flash and,
# in a debug build, the debug console.
#
# From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
# rp/src/CMakeLists.txt at commit e8574f6. Changed: the project is `rp`, as in
# the Atari ST's templates; cut: every build option but DEBUG_MODE (the ROMs,
# the screens, the schemes, the peripherals, the boot trace), the bus engine
# and its PIO program.

# compile_commands.json for clang-tidy (tools/dev/tidy.sh) and the editor.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Release builds have no console; debug builds print through UART0.
if(DEFINED ENV{DEBUG_MODE})
    set(_DEBUG $ENV{DEBUG_MODE})
else()
    set(_DEBUG 0)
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

pico_sdk_init()

add_executable(${PROJECT_NAME}
        main.c
)

target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_LIST_DIR})

target_link_libraries(${PROJECT_NAME} PRIVATE
        pico_stdlib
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

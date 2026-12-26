# Writes build_id.h (RELEASE_BUILD_ID) and build_id.c (the same string as the
# release_build_id symbol in flash, which tools/dev/swd.py reads over SWD) with
# the git commit the firmware was built from. Run on every build, not only at
# configure time, so an incremental build never reports a stale ID.
#
#   <sha7>                     clean tree
#   <sha7>-dirty.<diff7>       uncommitted changes in rp/ or cmake/, untracked
#                              files there included; <diff7>
#                              hashes the diff, so different changes give
#                              different IDs and the same tree always gives
#                              the same ID. Changes elsewhere (docs, tools)
#                              do not reach the binary and do not count
#   $ENV{RELEASE_BUILD_ID}     when set (a source copy outside git); cut to 21
#                              characters
#   nogit                      not a git checkout
#
# Then +boottrace or +boottrace2 for a build with the boot trace, and +debug
# for a debug build, so the builds of one tree cannot be taken for each other
# on the device.
#
# Inputs: -DREPO_DIR=<repository root> -DOUT_DIR=<folder for the two files>
#         -DDEBUG_BUILD=<0|1>
#         -DBOOT_TRACE_BUILD=<0|1|2> (+boottrace, +boottrace2: the boot's
#                                    steps stamped, the crystal sampled)
#
# From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
# cmake/build_id.cmake at commit e8574f6 (itself from sidecartos's, from
# md-microfirmware-template). Cut: the suffixes of the build options this
# firmware does not have (its screens, schemes, ROM files and peripherals).

if(DEFINED ENV{RELEASE_BUILD_ID} AND NOT "$ENV{RELEASE_BUILD_ID}" STREQUAL "")
  set(BUILD_ID "$ENV{RELEASE_BUILD_ID}")
else()
  execute_process(
    COMMAND git rev-parse --short=7 HEAD
    WORKING_DIRECTORY "${REPO_DIR}"
    OUTPUT_VARIABLE SHA
    RESULT_VARIABLE SHA_RESULT
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(NOT SHA_RESULT EQUAL 0)
    set(BUILD_ID "nogit")
  else()
    # The submodules are excluded: their pointers are checked separately
    # (tools/dev/flash.sh).
    execute_process(
      COMMAND git diff HEAD --binary --ignore-submodules -- rp cmake
      WORKING_DIRECTORY "${REPO_DIR}"
      OUTPUT_VARIABLE DIFF
      ERROR_QUIET)
    # New files git does not track yet change the binary too, but do not
    # show in the diff: hash their names and contents in.
    execute_process(
      COMMAND git ls-files --others --exclude-standard -- rp cmake
      WORKING_DIRECTORY "${REPO_DIR}"
      OUTPUT_VARIABLE UNTRACKED
      OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(NOT "${UNTRACKED}" STREQUAL "")
      string(REPLACE "\n" ";" UNTRACKED_LIST "${UNTRACKED}")
      foreach(f IN LISTS UNTRACKED_LIST)
        file(SHA1 "${REPO_DIR}/${f}" f_hash)
        string(APPEND DIFF "untracked ${f} ${f_hash}\n")
      endforeach()
    endif()
    if("${DIFF}" STREQUAL "")
      set(BUILD_ID "${SHA}")
    else()
      string(SHA1 DIFF_HASH "${DIFF}")
      string(SUBSTRING "${DIFF_HASH}" 0 7 DIFF_HASH)
      set(BUILD_ID "${SHA}-dirty.${DIFF_HASH}")
    endif()
  endif()
endif()

# Longest shape is 21 characters (<sha7>-dirty.<diff7>), 38 with
# +boottrace2+debug.
string(SUBSTRING "${BUILD_ID}" 0 21 BUILD_ID)
if(BOOT_TRACE_BUILD STREQUAL "1")
  set(BUILD_ID "${BUILD_ID}+boottrace")
elseif(BOOT_TRACE_BUILD STREQUAL "2")
  set(BUILD_ID "${BUILD_ID}+boottrace2")
endif()
if(DEBUG_BUILD)
  set(BUILD_ID "${BUILD_ID}+debug")
endif()

function(write_if_changed path content)
  if(EXISTS "${path}")
    file(READ "${path}" old)
  else()
    set(old "")
  endif()
  if(NOT "${old}" STREQUAL "${content}")
    file(WRITE "${path}" "${content}")
  endif()
endfunction()

write_if_changed("${OUT_DIR}/build_id.h"
  "#pragma once\n#define RELEASE_BUILD_ID \"${BUILD_ID}\"\nextern const char release_build_id[];\n")
write_if_changed("${OUT_DIR}/build_id.c"
  "#include \"build_id.h\"\nconst char release_build_id[] = RELEASE_BUILD_ID;\n")

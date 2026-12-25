# SPDX-FileCopyrightText: 2026 Krita Studio
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Compiler tuning for the Galaxy Tab S11 Ultra (MediaTek Dimensity 9400+:
# Cortex-X925, X4 and A720 cores). Loaded right after Krita's project() call,
# see cmake-args.d/10-tuning.args. Each part can be switched off on its own
# with an environment variable, so a build without it can be compared:
#
#   STUDIO_TUNE_CPU=0   no processor-specific code
#   STUDIO_LTO=0        no link-time optimization
#   STUDIO_PGO=record   build that records which code is used while painting
#   STUDIO_PGO=use      build optimized with STUDIO_PGO_PROFILE (.profdata)

# project() is also called in subfolders; only the first call counts.
if(NOT CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    return()
endif()
if(NOT ANDROID OR NOT ANDROID_ABI STREQUAL "arm64-v8a")
    message(STATUS "Studio tuning: not arm64 Android, nothing to do")
    return()
endif()

set(_studio_flags)
set(_studio_link)

# Processor. Clang 18 (NDK 27) does not know the X925 yet; the X4 is its
# closest relative. SVE is left out on purpose: whether the tablet's Android
# lets apps use it is unchecked, and if not, the app would crash at start.
if(NOT "$ENV{STUDIO_TUNE_CPU}" STREQUAL "0")
    list(APPEND _studio_flags -march=armv8.7-a+fp16+dotprod+i8mm+bf16 -mtune=cortex-x4)
endif()

# ThinLTO: optimizes across source files at link time. The cache makes
# repeated builds link only what changed.
if(NOT "$ENV{STUDIO_LTO}" STREQUAL "0")
    if("$ENV{STUDIO_LTO_CACHE}" STREQUAL "")
        set(_studio_lto_cache "${CMAKE_BINARY_DIR}/thinlto-cache")
    else()
        set(_studio_lto_cache "$ENV{STUDIO_LTO_CACHE}")
    endif()
    list(APPEND _studio_flags -flto=thin)
    list(APPEND _studio_link -fuse-ld=lld
        "LINKER:--thinlto-cache-dir=${_studio_lto_cache}"
        "LINKER:--thinlto-cache-policy=cache_size_bytes=1500m")
    # Each link already uses all cores.
    set_property(GLOBAL APPEND PROPERTY JOB_POOLS studio_link=2)
    set(CMAKE_JOB_POOL_LINK studio_link)
endif()

if("$ENV{STUDIO_PGO}" STREQUAL "record")
    # Android ends apps without warning, so the counters live directly in the
    # file (%c) instead of being written at exit. Clang adds the file name, one
    # per library. Collect with bench/pgo-collect.sh.
    list(APPEND _studio_flags
        "-fprofile-generate=/storage/emulated/0/Android/data/$ENV{STUDIO_APPLICATION_ID}/files/pgo%c"
        "SHELL:-mllvm -runtime-counter-relocation")
elseif("$ENV{STUDIO_PGO}" STREQUAL "use")
    if(NOT EXISTS "$ENV{STUDIO_PGO_PROFILE}")
        message(FATAL_ERROR "STUDIO_PGO=use, but there is no profile at '$ENV{STUDIO_PGO_PROFILE}'")
    endif()
    list(APPEND _studio_flags "-fprofile-use=$ENV{STUDIO_PGO_PROFILE}"
        -Wno-profile-instr-unprofiled -Wno-profile-instr-out-of-date)
endif()

message(STATUS "Studio tuning, compile: ${_studio_flags}")
message(STATUS "Studio tuning, link: ${_studio_link}")
add_compile_options(${_studio_flags})
add_link_options(${_studio_flags} ${_studio_link})

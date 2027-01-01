# BitPrism16 — Universal NES / Famicom / Dendy / FDS ABI v2 Plugin (libfceumm_prism_plugin.so)
# Builds the pinned, source-included FCEUmm variant without embedded Venus firmware.

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.22.1)
    project(fceumm_prism_standalone LANGUAGES C CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
endif()

# No network/submodule fallback: source and binaries must correspond to this exact archive.
set(FCEUMM_ARCHIVE "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/fceumm-clean-dac51b8.tar.gz")
set(FCEUMM_ARCHIVE_SHA "84119a6bf96d938d57b99c2130aa305916ba4e8b36f75121e82d88cacf516fdc")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${FCEUMM_ARCHIVE}")
file(SHA256 "${FCEUMM_ARCHIVE}" FCEUMM_GOT_SHA)
if(NOT FCEUMM_GOT_SHA STREQUAL FCEUMM_ARCHIVE_SHA)
    message(FATAL_ERROR "Unexpected FCEUmm release source archive")
endif()
set(FCEUMM_ROOT "${CMAKE_CURRENT_BINARY_DIR}/fceumm-source-${FCEUMM_ARCHIVE_SHA}")
file(MAKE_DIRECTORY "${FCEUMM_ROOT}")
file(ARCHIVE_EXTRACT INPUT "${FCEUMM_ARCHIVE}" DESTINATION "${FCEUMM_ROOT}")
set(FCEUMM_SRC  "${FCEUMM_ROOT}/src")
set(FCEUMM_LR_COMMON "${FCEUMM_SRC}/drivers/libretro/libretro-common")
set(FCEUMM_PRISM_DIR "${CMAKE_CURRENT_BINARY_DIR}/fceumm_ppu_prism")

if(NOT EXISTS "${FCEUMM_SRC}/ppu.c")
    message(FATAL_ERROR "FCEUmm source archive missing src/ppu.c at ${FCEUMM_ROOT}")
endif()

# Re-run configure automatically whenever patch_fceumm_ppu.cmake changes
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/patch_fceumm_ppu.cmake"
)

# Generate submodule-clean patched ppu.c inside build directory
execute_process(
    COMMAND "${CMAKE_COMMAND}"
        "-DFCEUMM_SRC_DIR=${FCEUMM_SRC}"
        "-DOUT_DIR=${FCEUMM_PRISM_DIR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/patch_fceumm_ppu.cmake"
    RESULT_VARIABLE PATCH_RES
)
if(NOT PATCH_RES EQUAL 0)
    message(FATAL_ERROR "Failed to generate patched fceumm ppu.c")
endif()

file(GLOB FCEUMM_BOARD_SOURCES CONFIGURE_DEPENDS "${FCEUMM_SRC}/boards/*.c")
file(GLOB FCEUMM_INPUT_SOURCES CONFIGURE_DEPENDS "${FCEUMM_SRC}/input/*.c")

set(FCEUMM_CORE_C_SOURCES
    ${FCEUMM_BOARD_SOURCES}
    ${FCEUMM_INPUT_SOURCES}
    "${FCEUMM_SRC}/drivers/libretro/libretro.c"
    "${FCEUMM_SRC}/drivers/libretro/libretro_dipswitch.c"
    "${FCEUMM_SRC}/cart.c"
    "${FCEUMM_SRC}/cheat.c"
    "${FCEUMM_SRC}/crc32.c"
    "${FCEUMM_SRC}/fceu-endian.c"
    "${FCEUMM_SRC}/fceu-memory.c"
    "${FCEUMM_SRC}/fceu.c"
    "${FCEUMM_SRC}/fds.c"
    "${FCEUMM_SRC}/fds_apu.c"
    "${FCEUMM_SRC}/file.c"
    "${FCEUMM_SRC}/filter.c"
    "${FCEUMM_SRC}/general.c"
    "${FCEUMM_SRC}/input.c"
    "${FCEUMM_SRC}/md5.c"
    "${FCEUMM_SRC}/nsf.c"
    "${FCEUMM_SRC}/palette.c"
    "${FCEUMM_PRISM_DIR}/ppu.c"
    "${FCEUMM_SRC}/sound.c"
    "${FCEUMM_SRC}/state.c"
    "${FCEUMM_SRC}/video.c"
    "${FCEUMM_SRC}/vsuni.c"
    "${FCEUMM_SRC}/ines.c"
    "${FCEUMM_SRC}/unif.c"
    "${FCEUMM_SRC}/x6502.c"
    "${FCEUMM_LR_COMMON}/compat/compat_posix_string.c"
    "${FCEUMM_LR_COMMON}/compat/compat_snprintf.c"
    "${FCEUMM_LR_COMMON}/compat/compat_strcasestr.c"
    "${FCEUMM_LR_COMMON}/compat/compat_strl.c"
    "${FCEUMM_LR_COMMON}/compat/fopen_utf8.c"
    "${FCEUMM_LR_COMMON}/encodings/encoding_crc32.c"
    "${FCEUMM_LR_COMMON}/encodings/encoding_utf.c"
    "${FCEUMM_LR_COMMON}/features/features_cpu.c"
    "${FCEUMM_LR_COMMON}/file/file_path.c"
    "${FCEUMM_LR_COMMON}/file/file_path_io.c"
    "${FCEUMM_LR_COMMON}/streams/file_stream.c"
    "${FCEUMM_LR_COMMON}/string/rstrtod.c"
    "${FCEUMM_LR_COMMON}/string/stdstring.c"
    "${FCEUMM_LR_COMMON}/time/rtime.c"
    "${FCEUMM_LR_COMMON}/vfs/vfs_implementation.c"
)

add_library(fceumm_prism_plugin SHARED
    ${FCEUMM_CORE_C_SOURCES}
    "${CMAKE_CURRENT_SOURCE_DIR}/fceumm_runtime.cpp"
)

set_target_properties(fceumm_prism_plugin PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
    C_VISIBILITY_PRESET hidden
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)

target_include_directories(fceumm_prism_plugin PRIVATE
    "${FCEUMM_SRC}/drivers/libretro"
    "${FCEUMM_LR_COMMON}/include"
    "${FCEUMM_SRC}"
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../.."
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../plugin-sdk/include"
)

# RETRO_API= keeps retro_* hidden so only bp_* ABI v2 symbols are exported
target_compile_definitions(fceumm_prism_plugin PRIVATE
    __LIBRETRO__
    FRONTEND_SUPPORTS_RGB888
    FCEU_VERSION_NUMERIC=9901
    PATH_MAX=1024
    RETRO_API=
    $<$<CXX_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>
    $<$<C_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>
)

if(MSVC)
    target_compile_options(fceumm_prism_plugin PRIVATE /W0 /O2)
else()
    target_compile_options(fceumm_prism_plugin PRIVATE
        -O2
        -fno-strict-aliasing
        -fwrapv
        -Wno-everything
    )
    if(ANDROID)
        target_link_options(fceumm_prism_plugin PRIVATE "-Wl,-z,max-page-size=16384")
    endif()
endif()

if(ANDROID)
    target_link_libraries(fceumm_prism_plugin PRIVATE log m)
elseif(WIN32)
    target_link_libraries(fceumm_prism_plugin PRIVATE)
else()
    target_link_libraries(fceumm_prism_plugin PRIVATE m pthread dl)
endif()

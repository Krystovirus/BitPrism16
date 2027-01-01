# BitPrism16 — Real bsnes-hd ABI v2 Plugin (libbsnes_hd_plugin.so)
# Builds the bundled modified DerKoun/bsnes-hd sources with an open IPL and no original firmware.

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.22.1)
    project(bsnes_hd_standalone LANGUAGES C CXX)
endif()

# Actual corresponding source, independent of upstream submodule/network.
set(BSNES_ARCHIVE "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/bsnes-clean-source.tar.gz")
file(SHA256 "${BSNES_ARCHIVE}" BSNES_DIGEST)
if(NOT BSNES_DIGEST STREQUAL "7c8dc0a8eefc64c6adff6d7481283834bc6d84a3dae0b85cfb989145f7d0f260")
  message(FATAL_ERROR "bsnes sanitized source archive hash mismatch")
endif()
# Digest-qualified build directory avoids old/dirty upstream checkout residue.
set(BSNES_ROOT "${CMAKE_CURRENT_BINARY_DIR}/src-${BSNES_DIGEST}")
if(NOT EXISTS "${BSNES_ROOT}/.extracted")
  file(MAKE_DIRECTORY "${BSNES_ROOT}")
  file(ARCHIVE_EXTRACT INPUT "${BSNES_ARCHIVE}" DESTINATION "${BSNES_ROOT}")
  file(WRITE "${BSNES_ROOT}/.extracted" "${BSNES_DIGEST}")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${BSNES_ARCHIVE}")
set(BSNES_SRC  "${BSNES_ROOT}/bsnes")
set(PPU_PRISM_DIR "${CMAKE_CURRENT_BINARY_DIR}/ppu_fast_prism")

if(NOT EXISTS "${BSNES_SRC}/sfc/sfc.hpp")
    message(FATAL_ERROR "Sanitized bsnes source unpack failed: ${BSNES_ROOT}")
endif()

# Re-run configure automatically whenever patch_ppu_fast.cmake changes
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/patch_ppu_fast.cmake"
)

# Generate submodule-clean patched ppu-fast/ppu.cpp & ppu-fast/line.cpp at configure time
execute_process(
    COMMAND "${CMAKE_COMMAND}"
        "-DBSNES_PPU_FAST_DIR=${BSNES_SRC}/sfc/ppu-fast"
        "-DOUT_DIR=${PPU_PRISM_DIR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/patch_ppu_fast.cmake"
    RESULT_VARIABLE PATCH_RES
)
if(NOT PATCH_RES EQUAL 0)
    message(FATAL_ERROR "Failed to generate patched bsnes-hd ppu-fast sources")
endif()

set(BSNES_GB_C_SOURCES
    "${BSNES_SRC}/gb/Core/apu.c"
    "${BSNES_SRC}/gb/Core/camera.c"
    "${BSNES_SRC}/gb/Core/display.c"
    "${BSNES_SRC}/gb/Core/gb.c"
    "${BSNES_SRC}/gb/Core/joypad.c"
    "${BSNES_SRC}/gb/Core/mbc.c"
    "${BSNES_SRC}/gb/Core/memory.c"
    "${BSNES_SRC}/gb/Core/printer.c"
    "${BSNES_SRC}/gb/Core/random.c"
    "${BSNES_SRC}/gb/Core/rewind.c"
    "${BSNES_SRC}/gb/Core/save_state.c"
    "${BSNES_SRC}/gb/Core/sgb.c"
    "${BSNES_SRC}/gb/Core/sm83_cpu.c"
    "${BSNES_SRC}/gb/Core/symbol_hash.c"
    "${BSNES_SRC}/gb/Core/timing.c"
)

set(BSNES_CPP_SOURCES
    "${BSNES_SRC}/emulator/emulator.cpp"

    "${BSNES_SRC}/processor/arm7tdmi/arm7tdmi.cpp"
    "${BSNES_SRC}/processor/spc700/spc700.cpp"
    "${BSNES_SRC}/processor/wdc65816/wdc65816.cpp"

    "${BSNES_SRC}/sfc/interface/interface.cpp"
    "${BSNES_SRC}/sfc/system/system.cpp"
    "${BSNES_SRC}/sfc/controller/controller.cpp"
    "${BSNES_SRC}/sfc/cartridge/cartridge.cpp"
    "${BSNES_SRC}/sfc/memory/memory.cpp"
    "${BSNES_SRC}/sfc/cpu/cpu.cpp"
    "${BSNES_SRC}/sfc/smp/smp.cpp"
    "${BSNES_SRC}/sfc/dsp/dsp.cpp"
    "${BSNES_SRC}/sfc/ppu/ppu.cpp"
    "${PPU_PRISM_DIR}/ppu.cpp"
    "${BSNES_SRC}/sfc/expansion/expansion.cpp"
    "${BSNES_SRC}/sfc/coprocessor/coprocessor.cpp"
    "${BSNES_SRC}/sfc/slot/slot.cpp"

    "${CMAKE_CURRENT_SOURCE_DIR}/bsnes_hd_runtime.cpp"
)

add_library(bsnes_hd_plugin SHARED
    "${CMAKE_CURRENT_SOURCE_DIR}/libco_safe.c"
    ${BSNES_GB_C_SOURCES}
    ${BSNES_CPP_SOURCES}
)

set_target_properties(bsnes_hd_plugin PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)

target_include_directories(bsnes_hd_plugin PRIVATE
    "${PPU_PRISM_DIR}"
    "${BSNES_SRC}/sfc/ppu-fast"
    "${BSNES_SRC}"
    "${BSNES_ROOT}"
    "${BSNES_ROOT}/libco"
    "${CMAKE_CURRENT_SOURCE_DIR}/../.."
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../plugin-sdk/include"
)

target_compile_definitions(bsnes_hd_plugin PRIVATE
    BUILD_PERFORMANCE
    GB_INTERNAL
    DISABLE_DEBUGGER
    _GNU_SOURCE
    $<$<PLATFORM_ID:Android>:API_POSIX>
)

if(MSVC)
    target_compile_options(bsnes_hd_plugin PRIVATE /W0 /O2)
else()
    target_compile_options(bsnes_hd_plugin PRIVATE
        -O2
        -fno-strict-aliasing
        -fwrapv
        -Wno-everything
    )
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND ANDROID)
        target_link_options(bsnes_hd_plugin PRIVATE "-Wl,-z,max-page-size=16384")
    endif()
endif()

if(ANDROID)
    target_link_libraries(bsnes_hd_plugin PRIVATE log dl m)
elseif(WIN32)
    target_link_libraries(bsnes_hd_plugin PRIVATE ws2_32 ole32)
else()
    target_link_libraries(bsnes_hd_plugin PRIVATE dl m pthread)
endif()

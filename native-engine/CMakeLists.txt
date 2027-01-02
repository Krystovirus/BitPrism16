cmake_minimum_required(VERSION 3.22.1)
project(bitprism_engine LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BITPRISM_BUILD_TEST_PLUGIN "Build TestPrismRuntime ABI v2 plugin (.so)" ON)
option(BITPRISM_BUILD_BSNES_HD "Build real bsnes-hd ABI v2 plugin (.so)" ON)
option(BITPRISM_BUILD_FCEUMM "Build universal NES/Dendy/FDS FCEUmm Prism ABI v2 plugin (.so)" ON)
option(BITPRISM_BUILD_TRIFORGE_PLUGIN "Build Triforge NativeAOT ABI v2 wrapper plugin (.so)" ON)

set(PLUGIN_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../plugin-sdk/include")

# --- Compile all 12 GLSL 450 shaders for standalone CMake; Gradle owns APK assets ---
option(BITPRISM_GRADLE_SHADERS "Gradle compiles app shader assets before mergeAssets" OFF)
if(NOT BITPRISM_GRADLE_SHADERS)
find_program(GLSLC_BIN glslc
    HINTS
        "${ANDROID_NDK}/shader-tools/${ANDROID_HOST_TAG}"
        "${ANDROID_NDK}/shader-tools/windows-x86_64"
        "${ANDROID_NDK}/shader-tools/linux-x86_64"
        "${ANDROID_NDK}/shader-tools/darwin-x86_64"
)
if(NOT GLSLC_BIN)
    message(FATAL_ERROR "glslc not found in ANDROID_NDK=${ANDROID_NDK}")
endif()

set(SHADER_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/render/shaders")
set(SHADER_OUT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../app/src/main/assets/shaders")
file(MAKE_DIRECTORY "${SHADER_OUT_DIR}")

set(PRISM_SHADERS
    fullscreen.vert
    prism_handheld_relief.vert
    prism_gbuffer_base.frag
    prism_pbr_tile.vert
    prism_pbr_tile.frag
    prism_water.frag
    prism_jfa_sdf.comp
    prism_radiance_cascades.comp
    prism_deferred_pbr.frag
    prism_kawase_down.frag
    prism_kawase_up.frag
    prism_tonemap_agx.frag
)

set(SPV_OUTPUTS "")
foreach(SH ${PRISM_SHADERS})
    set(IN_FILE  "${SHADER_SRC_DIR}/${SH}")
    set(OUT_FILE "${SHADER_OUT_DIR}/${SH}.spv")
    add_custom_command(
        OUTPUT "${OUT_FILE}"
        COMMAND "${GLSLC_BIN}" -O --target-env=vulkan1.1 "${IN_FILE}" -o "${OUT_FILE}"
        DEPENDS "${IN_FILE}"
        COMMENT "Compiling Vulkan 1.1 SPIR-V: ${SH}"
    )
    list(APPEND SPV_OUTPUTS "${OUT_FILE}")
endforeach()

add_custom_target(prism_shaders ALL DEPENDS ${SPV_OUTPUTS})
endif()

# --- Main native engine library loaded by Kotlin ---
add_library(bitprism_engine SHARED
    jni/jni_bridge.cpp
    router/runtime_router.cpp
    render/prism_driver_loader.cpp
    render/prism_vulkan.cpp
    audio/prism_audio.cpp
)

if(TARGET prism_shaders)
    add_dependencies(bitprism_engine prism_shaders)
endif()

target_include_directories(bitprism_engine PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PLUGIN_SDK_DIR}
)

target_compile_definitions(bitprism_engine PRIVATE
    VK_NO_PROTOTYPES
    VK_USE_PLATFORM_ANDROID_KHR
)

# 16 KB ELF page alignment for Android 15+ devices
target_link_options(bitprism_engine PRIVATE "-Wl,-z,max-page-size=16384")

find_library(log-lib log)
find_library(android-lib android)
find_library(aaudio-lib aaudio)

target_link_libraries(bitprism_engine PRIVATE
    ${log-lib}
    ${android-lib}
    ${aaudio-lib}
    dl
)

# --- Built-in ABI v2 test sandbox plugin (Hyrule Bridge UHD + WRAM/SRAM + Audio) ---
if(BITPRISM_BUILD_TEST_PLUGIN)
    add_library(test_prism_plugin SHARED
        cores/test_plugin/test_prism_plugin.cpp
    )
    set_target_properties(test_prism_plugin PROPERTIES
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
    )
    target_include_directories(test_prism_plugin PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PLUGIN_SDK_DIR}
    )
    target_link_options(test_prism_plugin PRIVATE "-Wl,-z,max-page-size=16384")
endif()

# --- Real bsnes-hd ABI v2 plugin (SNES + Widescreen + Prism PPU Z-Tap) ---
if(BITPRISM_BUILD_BSNES_HD)
    add_subdirectory(cores/bsnes_hd_adapter)
endif()

# --- Universal NES / Famicom / Dendy / FDS ABI v2 plugin (FCEUmm + Prism PPU Z-Tap) ---
if(BITPRISM_BUILD_FCEUMM)
    add_subdirectory(cores/fceumm_adapter)
endif()

# --- Triforge NativeAOT ABI v2 plugin wrapper (ALttP + Zelda 1 + Zelda 2) ---
if(BITPRISM_BUILD_TRIFORGE_PLUGIN AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cores/triforge_adapter/CMakeLists.txt")
    add_subdirectory(cores/triforge_adapter)
endif()

# Stage 3B: keep the unmodified upstream libretro core in a separate DSO.
# No source download or host compiler is invoked during Gradle configuration.
option(BITPRISM_BUILD_GBADUO "Build GB/GBC/GBA runtime for the pinned gba-duo libretro core" ON)
if(BITPRISM_BUILD_GBADUO)
    set(GBADUO_LIBRETRO_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/gbaduo")
    if(ANDROID AND NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../app/src/main/jniLibs/${ANDROID_ABI}/libgbaduo_core.so")
        message(FATAL_ERROR "Missing gba-duo core for ${ANDROID_ABI}: run scripts/build_gbaduo_core.sh (Linux/WSL) first or install the matching Stage 3B prebuilt under app/src/main/jniLibs/${ANDROID_ABI}.")
    endif()
    add_subdirectory(cores/gbaduo_adapter)
endif()

if(ANDROID)
    add_subdirectory(cores/sega_adapter)
endif()

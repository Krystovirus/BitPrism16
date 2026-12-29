# BitPrism16 — Triforge Trilogy NativeAOT ABI v2 C++ Wrapper (libtriforge_plugin.so)
# Bridges BitPrism16's C++ IRuntime ABI v2 cleanly to libtriforge_aot_core.so (.NET NativeAOT).

add_library(triforge_plugin SHARED
    "${CMAKE_CURRENT_SOURCE_DIR}/triforge_runtime.cpp"
)

set_target_properties(triforge_plugin PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)

target_include_directories(triforge_plugin PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../.."
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../plugin-sdk/include"
)

if(ANDROID)
    target_link_options(triforge_plugin PRIVATE "-Wl,-z,max-page-size=16384")
    target_link_libraries(triforge_plugin PRIVATE dl log)
elseif(NOT WIN32)
    target_link_libraries(triforge_plugin PRIVATE dl)
endif()

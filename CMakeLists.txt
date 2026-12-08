cmake_minimum_required(VERSION 3.25)

project(ckmpm
    VERSION 1.1.1
    DESCRIPTION "CK-MPM vs quadratic MLS-MPM on laptop GPUs (Vulkan compute)"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Static CRT on MSVC (/MT, /MTd), also for fetched dependencies.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)

# Off by default on Windows: packages found there (e.g. the Vulkan SDK's SDL3/volk/glm) are
# built against the dynamic CRT (/MD) and do not link with our static CRT (/MT).
if(WIN32)
    set(_ckmpm_system_deps_default OFF)
else()
    set(_ckmpm_system_deps_default ON)
endif()
option(CKMPM_USE_SYSTEM_DEPS "Use installed packages when found, fetch the rest"
       ${_ckmpm_system_deps_default})

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CompilerWarnings)
include(Dependencies)
include(Shaders)
include(Fonts)
include(CheckCXXSourceCompiles)

enable_testing()

# --- ckmpm_core: everything except the entry point --------------------------
add_library(ckmpm_core STATIC
    src/app/cli.cpp
    src/app/run_sim.cpp
    src/gpu/buffer.cpp
    src/gpu/commands.cpp
    src/gpu/compute.cpp
    src/gpu/context.cpp
    src/gpu/renderdoc.cpp
    src/gpu/selftest.cpp
    src/gpu/selftest_strategies.cpp
    src/gpu/timer.cpp
    src/gpu/vma.cpp
    src/sim/cpu_reference.cpp
    src/sim/gpu_simulator.cpp
    src/sim/metrics.cpp
    src/sim/scene.cpp
    src/sim/sim_params.cpp
    src/sim/snapshot.cpp
    src/sim/strategy_select.cpp
    src/viewer/demo_state.cpp
    src/viewer/frame_recorder.cpp
    src/viewer/frame_stats.cpp
    src/viewer/imgui_layer.cpp
    src/viewer/point_renderer.cpp
    src/viewer/swapchain.cpp
    src/viewer/ui.cpp
    src/viewer/viewer.cpp)
target_include_directories(ckmpm_core PUBLIC src)
# renderdoc_app.h (RenderDoc in-app API, MIT): header only, vendored.
target_include_directories(ckmpm_core SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/renderdoc)
# shaders/shared/sim_shared.h is included by both C++ and GLSL.
target_include_directories(ckmpm_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/shaders)
target_compile_definitions(ckmpm_core PUBLIC CKMPM_VERSION="${PROJECT_VERSION}")
target_link_libraries(ckmpm_core PUBLIC
    Vulkan::Headers
    volk::volk
    GPUOpen::VulkanMemoryAllocator
    vk-bootstrap::vk-bootstrap
    SDL3::SDL3
    glm::glm
    imgui
    ${CMAKE_DL_LIBS})
ckmpm_add_shaders(TARGET ckmpm_core SOURCES
    shaders/selftest.comp
    shaders/clear_grid.comp
    shaders/material.comp
    shaders/p2g.comp
    shaders/p2g_gcoop_w8.comp
    shaders/p2g_gcoop_w16.comp
    shaders/p2g_gcoop_w32.comp
    shaders/p2g_gcoop_w64.comp
    shaders/p2g_gcoop_w128.comp
    shaders/p2g_gcser.comp
    shaders/p2g_satom.comp
    shaders/p2g_satom_fx.comp
    shaders/p2g_satom_fx_direct.comp
    shaders/bins_clear.comp
    shaders/bins_count.comp
    shaders/bins_scan_block.comp
    shaders/bins_scan_add.comp
    shaders/bins_fill.comp
    shaders/grid_update.comp
    shaders/g2p.comp
    shaders/points.vert
    shaders/points.frag
    shaders/box.vert
    shaders/box.frag)
ckmpm_add_fonts(TARGET ckmpm_core SOURCES
    ${imgui_SOURCE_DIR}/misc/fonts/Roboto-Medium.ttf)
ckmpm_set_warnings(ckmpm_core)

# --- ckmpm: the application -------------------------------------------------
add_executable(ckmpm src/app/main.cpp)
target_link_libraries(ckmpm PRIVATE ckmpm_core)
ckmpm_set_warnings(ckmpm)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang)$")
    # Release binaries must run on any glibc >= 2.35 system without our libstdc++.
    # -static-libstdc++ only makes sense when the standard library is libstdc++
    # (GCC, or Clang without -stdlib=libc++).
    check_cxx_source_compiles("
        #include <version>
        #ifndef __GLIBCXX__
        #error not libstdc++
        #endif
        int main() {}" CKMPM_STDLIB_IS_LIBSTDCXX)
    if(CKMPM_STDLIB_IS_LIBSTDCXX)
        target_link_options(ckmpm PRIVATE -static-libstdc++ -static-libgcc)
        # CMake appends the C compiler's implicit libraries that the C++ one lacks
        # (we link C code: SDL3, volk). Recent GCC names one -lgcc_s_asneeded, which
        # resolves _Unwind_* from libgcc_s.so before -static-libgcc's libgcc_eh.a
        # is searched, leaving a libgcc_s.so.1 dependency in the binary.
        list(FILTER CMAKE_C_IMPLICIT_LINK_LIBRARIES EXCLUDE REGEX "^gcc_s")
    endif()
endif()

# --- ckmpm_tests: doctest unit tests -----------------------------------------
add_executable(ckmpm_tests
    tests/test_main.cpp
    tests/test_authors_crosscheck.cpp
    tests/test_cli.cpp
    tests/test_demo_state.cpp
    tests/test_cpu_reference.cpp
    tests/test_metrics.cpp
    tests/test_scene.cpp
    tests/test_snapshot.cpp
    tests/test_strategy_select.cpp
    tests/test_gpu_math.cpp
    tests/test_p2g_strategies.cpp
    tests/test_shaders.cpp
    tests/test_sim_params.cpp
    tests/test_timer_math.cpp)
target_link_libraries(ckmpm_tests PRIVATE ckmpm_core doctest::doctest)
target_compile_definitions(ckmpm_tests PRIVATE
    CKMPM_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
ckmpm_set_warnings(ckmpm_tests)
add_test(NAME ckmpm_tests COMMAND ckmpm_tests)

include(Packaging)

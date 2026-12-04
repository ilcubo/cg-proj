cmake_minimum_required(VERSION 3.25)

project(ckmpm
    VERSION 0.1.0
    DESCRIPTION "CK-MPM vs quadratic MLS-MPM on laptop GPUs (Vulkan compute)"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Static CRT on MSVC (/MT, /MTd), also for fetched dependencies.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)

option(CKMPM_USE_SYSTEM_DEPS "Use installed packages when found, fetch the rest" ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CompilerWarnings)
include(Dependencies)
include(Shaders)

enable_testing()

# --- ckmpm_core: everything except the entry point --------------------------
add_library(ckmpm_core STATIC
    src/app/cli.cpp
    src/gpu/context.cpp
    src/gpu/selftest.cpp
    src/gpu/timer.cpp
    src/gpu/vma.cpp
    src/viewer/imgui_layer.cpp
    src/viewer/swapchain.cpp
    src/viewer/viewer.cpp)
target_include_directories(ckmpm_core PUBLIC src)
target_compile_definitions(ckmpm_core PUBLIC CKMPM_VERSION="${PROJECT_VERSION}")
target_link_libraries(ckmpm_core PUBLIC
    Vulkan::Headers
    volk::volk
    GPUOpen::VulkanMemoryAllocator
    vk-bootstrap::vk-bootstrap
    SDL3::SDL3
    glm::glm
    imgui)
ckmpm_add_shaders(TARGET ckmpm_core SOURCES
    shaders/selftest.comp)
ckmpm_set_warnings(ckmpm_core)

# --- ckmpm: the application -------------------------------------------------
add_executable(ckmpm src/app/main.cpp)
target_link_libraries(ckmpm PRIVATE ckmpm_core)
ckmpm_set_warnings(ckmpm)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # Release binaries must run on any glibc >= 2.35 system without our libstdc++.
    target_link_options(ckmpm PRIVATE -static-libstdc++ -static-libgcc)
endif()

# --- ckmpm_tests: doctest unit tests -----------------------------------------
add_executable(ckmpm_tests
    tests/test_main.cpp
    tests/test_cli.cpp
    tests/test_shaders.cpp
    tests/test_timer_math.cpp)
target_link_libraries(ckmpm_tests PRIVATE ckmpm_core doctest::doctest)
ckmpm_set_warnings(ckmpm_tests)
add_test(NAME ckmpm_tests COMMAND ckmpm_tests)

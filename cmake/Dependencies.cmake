# Third-party dependencies. Every one is pinned to an exact release tag
# (checked with `git ls-remote --tags` on 2026-12-04).
#
# CKMPM_USE_SYSTEM_DEPS=ON  -> try find_package() first, fetch if not found (local dev;
#                              default on Linux, OFF by default on Windows, see CMakeLists.txt).
# CKMPM_USE_SYSTEM_DEPS=OFF -> always fetch (CI and release builds).
#
# All fetched projects are SYSTEM, so their headers do not trigger our warnings.

include(FetchContent)

if(CKMPM_USE_SYSTEM_DEPS)
    set(FETCHCONTENT_TRY_FIND_PACKAGE_MODE OPT_IN)
else()
    set(FETCHCONTENT_TRY_FIND_PACKAGE_MODE NEVER)
endif()

# Keep fetched projects quiet: no tests, docs, examples or install rules.
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)

# --- Vulkan headers (no loader: volk loads it at run time) -----------------
FetchContent_Declare(VulkanHeaders
    GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git
    GIT_TAG        vulkan-sdk-1.4.363.0
    GIT_SHALLOW    TRUE
    SYSTEM
    FIND_PACKAGE_ARGS CONFIG)

# --- volk ------------------------------------------------------------------
# volk's own header lookup prefers system headers over ours; we link Vulkan::Headers below.
set(VOLK_PULL_IN_VULKAN OFF CACHE BOOL "" FORCE)
set(VOLK_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(volk
    GIT_REPOSITORY https://github.com/zeux/volk.git
    GIT_TAG        vulkan-sdk-1.4.363.0
    GIT_SHALLOW    TRUE
    SYSTEM
    FIND_PACKAGE_ARGS CONFIG)

# --- Vulkan Memory Allocator ----------------------------------------------
FetchContent_Declare(VulkanMemoryAllocator
    GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
    GIT_TAG        v3.5.0
    GIT_SHALLOW    TRUE
    SYSTEM
    FIND_PACKAGE_ARGS CONFIG)

# --- vk-bootstrap ----------------------------------------------------------
set(VK_BOOTSTRAP_TEST OFF CACHE BOOL "" FORCE)
set(VK_BOOTSTRAP_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(vk-bootstrap
    GIT_REPOSITORY https://github.com/charles-lunarg/vk-bootstrap.git
    GIT_TAG        v1.4.363
    GIT_SHALLOW    TRUE
    SYSTEM
    FIND_PACKAGE_ARGS CONFIG)

# --- SDL3 (static) ---------------------------------------------------------
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG        release-3.4.22
    GIT_SHALLOW    TRUE
    SYSTEM
    FIND_PACKAGE_ARGS CONFIG)

# --- glm -------------------------------------------------------------------
set(GLM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG        1.0.3
    GIT_SHALLOW    TRUE
    SYSTEM
    FIND_PACKAGE_ARGS CONFIG)

# --- doctest ---------------------------------------------------------------
set(DOCTEST_WITH_TESTS OFF CACHE BOOL "" FORCE)
set(DOCTEST_NO_INSTALL ON CACHE BOOL "" FORCE)
FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG        v2.5.3
    GIT_SHALLOW    TRUE
    SYSTEM
    FIND_PACKAGE_ARGS CONFIG)

# --- Dear ImGui (no CMake project upstream: source only) -------------------
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.93.1
    GIT_SHALLOW    TRUE)

FetchContent_MakeAvailable(VulkanHeaders volk VulkanMemoryAllocator vk-bootstrap SDL3 glm doctest
                           imgui)

if(TARGET volk)  # fetched volk (a found package brings its own headers)
    target_link_libraries(volk PUBLIC Vulkan::Headers)
endif()

# The LunarG Vulkan SDK's volk package (and volk built with VOLK_STATIC_DEFINES)
# exports VK_USE_PLATFORM_{XLIB,XCB,WAYLAND,...}_KHR to everything that links
# it. <vulkan/vulkan.h> then includes <X11/Xlib.h>, whose macros (None, Bool,
# Status, Success, ...) break other headers, e.g. doctest's `None = 0`. We use
# no platform-specific Vulkan entry points (SDL creates the surface) and no
# VolkDeviceTable, so consumers do not need them: drop them from the interface.
foreach(_volk_target IN ITEMS volk::volk volk volk::volk_headers volk_headers)
    if(TARGET ${_volk_target})
        get_target_property(_volk_real ${_volk_target} ALIASED_TARGET)
        if(NOT _volk_real)
            set(_volk_real ${_volk_target})
        endif()
        get_target_property(_volk_defs ${_volk_real} INTERFACE_COMPILE_DEFINITIONS)
        if(_volk_defs)
            list(FILTER _volk_defs EXCLUDE REGEX "VK_USE_PLATFORM_")
            set_target_properties(${_volk_real} PROPERTIES
                INTERFACE_COMPILE_DEFINITIONS "${_volk_defs}")
        endif()
    endif()
endforeach()

# ImGui wrapped in our own static target with the SDL3 + Vulkan backends.
# The Vulkan backend loads functions through volk, never the loader directly.
add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp)
target_include_directories(imgui SYSTEM PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends)
target_compile_definitions(imgui PUBLIC IMGUI_IMPL_VULKAN_USE_VOLK)
target_link_libraries(imgui PUBLIC volk::volk SDL3::SDL3)

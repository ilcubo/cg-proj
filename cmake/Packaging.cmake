# Release packaging: `cpack` from the build directory (or `make package`) writes
#   Linux   ckmpm-<version>-linux-x86_64.tar.gz
#   Windows ckmpm-<version>-windows-x64.zip
# Archive layout (top directory = the package name):
#   bin/ckmpm[.exe]  README.md  THIRD_PARTY_LICENSES.md  docs/ai-use-log.md
# There is no LICENSE file in the repository yet (the README says so); add it to
# the install() below once one is chosen.
#
# Shaders are embedded and SDL3 is linked statically, so the executable is the
# whole program. Release packages must be built with CKMPM_USE_SYSTEM_DEPS=OFF
# (the `release` and `ci` presets set it, so `make package` does), otherwise a system SDL3 may be linked
# dynamically.

include_guard(GLOBAL)

# Everything we install goes into one component, so installs added by fetched
# dependencies never end up in the archive.
install(TARGETS ckmpm RUNTIME DESTINATION bin COMPONENT ckmpm)
install(FILES README.md THIRD_PARTY_LICENSES.md DESTINATION . COMPONENT ckmpm)
install(FILES docs/ai-use-log.md DESTINATION docs COMPONENT ckmpm)

if(WIN32)
    set(_ckmpm_pkg_platform "windows-x64")
    set(CPACK_GENERATOR ZIP)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(_ckmpm_pkg_platform "linux-${CMAKE_SYSTEM_PROCESSOR}")
    set(CPACK_GENERATOR TGZ)
else()
    set(_ckmpm_pkg_platform "${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
    set(CPACK_GENERATOR TGZ)
endif()

set(CPACK_PACKAGE_NAME "${PROJECT_NAME}")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_PACKAGE_FILE_NAME "${PROJECT_NAME}-${PROJECT_VERSION}-${_ckmpm_pkg_platform}")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
set(CPACK_COMPONENTS_ALL ckmpm)
set(CPACK_ARCHIVE_COMPONENT_INSTALL OFF)
set(CPACK_SOURCE_GENERATOR "")

include(CPack)

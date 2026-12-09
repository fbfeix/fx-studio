# OBS CMake Linux defaults module

include_guard(GLOBAL)

option(ENABLE_PULSEAUDIO "Enable PulseAudio support" ON)
option(ENABLE_WAYLAND "Enable building with support for Wayland" ON)

option(ENABLE_RELOCATABLE "Enable relocatable build" OFF)
option(ENABLE_PORTABLE_CONFIG "Enable support for portable config file location" OFF)

# Set default installation directories
include(GNUInstallDirs)

if(CMAKE_INSTALL_LIBDIR MATCHES "(CMAKE_SYSTEM_PROCESSOR)")
  string(REPLACE "CMAKE_SYSTEM_PROCESSOR" "${CMAKE_SYSTEM_PROCESSOR}" CMAKE_INSTALL_LIBDIR "${CMAKE_INSTALL_LIBDIR}")
endif()

if(ENABLE_RELOCATABLE)
  set(OBS_EXECUTABLE_RPATH "$ORIGIN/;$ORIGIN/../${CMAKE_INSTALL_LIBDIR}")
  set(OBS_LIBRARY_RPATH "$ORIGIN/")
  set(OBS_MODULE_RPATH "$ORIGIN/;$ORIGIN/..")
endif()

set(OBS_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/rundir")
set(OBS_EXECUTABLE_DESTINATION "${CMAKE_INSTALL_BINDIR}")
set(OBS_INCLUDE_DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/obs")
set(OBS_LIBRARY_DESTINATION "${CMAKE_INSTALL_LIBDIR}")
set(OBS_PLUGIN_DESTINATION "${CMAKE_INSTALL_LIBDIR}/obs-modules")
set(OBS_SCRIPT_PLUGIN_DESTINATION "${CMAKE_INSTALL_LIBDIR}/obs-scripting")
set(OBS_DATA_DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/obs")
set(OBS_CMAKE_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake")

# Set additional paths used by OBS for self-discovery
set(OBS_PLUGIN_PATH "${CMAKE_INSTALL_LIBDIR}/obs-modules/core")
set(OBS_SCRIPT_PLUGIN_PATH "${CMAKE_INSTALL_LIBDIR}/obs-scripting")
set(OBS_DATA_PATH "${OBS_DATA_DESTINATION}")
set(OBS_INSTALL_PREFIX "${CMAKE_INSTALL_PREFIX}")

# Enable find_package targets to become globally available targets
set(CMAKE_FIND_PACKAGE_TARGETS_GLOBAL TRUE)

# Ubuntu 24.04 cannot install the FFmpeg 8 and Mbed TLS 3 sonames this source
# links. The CI build for that release passes a prefix, and the package ships
# those libraries next to libobs.
set(OBS_BUNDLE_DEPS_DIR "" CACHE PATH "Directory with shared libraries to ship in the package")
if(OBS_BUNDLE_DEPS_DIR)
  file(GLOB _obs_bundled_deps "${OBS_BUNDLE_DEPS_DIR}/lib/lib*.so*")
  if(NOT _obs_bundled_deps OR _obs_bundled_deps STREQUAL "${OBS_BUNDLE_DEPS_DIR}/lib/lib*.so*")
    message(FATAL_ERROR "OBS_BUNDLE_DEPS_DIR is set but ${OBS_BUNDLE_DEPS_DIR}/lib has no shared libraries")
  endif()
  # install(FILES) has no FOLLOW_SYMLINK_CHAIN. file(INSTALL) keeps the
  # soname links and stages them into the package prefix on its own.
  string(REPLACE ";" "\" \"" _obs_bundled_deps_quoted "${_obs_bundled_deps}")
  set(
    _obs_bundle_install_code
    "file(INSTALL \"${_obs_bundled_deps_quoted}\" DESTINATION \"\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_LIBDIR}\" FOLLOW_SYMLINK_CHAIN)"
  )
  install(CODE "${_obs_bundle_install_code}" COMPONENT Runtime)
  # Modules are installed two directories below the libraries.
  set(OBS_EXECUTABLE_RPATH "\$ORIGIN:\$ORIGIN/..:\$ORIGIN/../..:\$ORIGIN/../../..:\$ORIGIN/../${CMAKE_INSTALL_LIBDIR}")
  set(OBS_LIBRARY_RPATH "\$ORIGIN:\$ORIGIN/..:\$ORIGIN/../..")
  set(OBS_MODULE_RPATH "\$ORIGIN:\$ORIGIN/..:\$ORIGIN/../..:\$ORIGIN/../../..")
endif()

include(cpackconfig)
include(ecmconfig)

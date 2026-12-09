#!/usr/bin/env bash
# The Ubuntu package is built for 24.04 and stays newer than the official deb.
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)

grep -q 'os: \[ubuntu-24.04, ubuntu-26.04\]' "${root}/.github/workflows/build-project.yaml"
grep -q 'set(CPACK_DEBIAN_PACKAGE_EPOCH 1)' "${root}/cmake/linux/cpackconfig.cmake"

work=$(mktemp -d)
trap 'rm -rf "${work}"' EXIT

cat > "${work}/apt-cache" <<'EOF'
#!/bin/sh
pkg=
for arg in "$@"; do
  case "${arg}" in
    policy) ;;
    *) pkg=${arg} ;;
  esac
done
case "${pkg}" in
  qt6-svg-dev|libfreetype-dev) echo "  Candidate: 1.0" ;;
  *) echo "  Candidate: (none)" ;;
esac
EOF
chmod +x "${work}/apt-cache"

pick() {
  PATH="${work}:${PATH}" "${root}/.github/scripts/first-package" "$@"
}

[[ $(pick libqt6svg6-dev qt6-svg-dev) == qt6-svg-dev ]]
[[ $(pick libfreetype6-dev libfreetype-dev) == libfreetype-dev ]]

cat > "${work}/apt-cache" <<'EOF'
#!/bin/sh
pkg=
for arg in "$@"; do
  case "${arg}" in
    policy) ;;
    *) pkg=${arg} ;;
  esac
done
case "${pkg}" in
  libqt6svg6-dev|libfreetype6-dev) echo "  Candidate: 1.0" ;;
  *) echo "  Candidate: (none)" ;;
esac
EOF
chmod +x "${work}/apt-cache"

[[ $(pick libqt6svg6-dev qt6-svg-dev) == libqt6svg6-dev ]]
[[ $(pick libfreetype6-dev libfreetype-dev) == libfreetype6-dev ]]

# Ubuntu 24.04's FFmpeg is 6.1 and its Mbed TLS is 2.28. The 24.04 package
# has to carry FFmpeg 8 and Mbed TLS 3. The 26.04 build keeps the system copies.
noble="${root}/.github/scripts/build-noble-deps"
[[ -x "${noble}" ]]
grep -q 'FFMPEG_VERSION=8.0.4' "${noble}"
grep -q 'MBEDTLS_VERSION=3.6.8' "${noble}"
grep -Eq 'FFMPEG_SHA256=[0-9a-f]{64}' "${noble}"
grep -Eq 'MBEDTLS_SHA256=[0-9a-f]{64}' "${noble}"
grep -q "patchelf --set-rpath '\$ORIGIN'" "${noble}"

setup="${root}/.github/scripts/utils.zsh/setup_ubuntu"
grep -q 'version_id' "${setup}"
grep -q '\[\[ ${version_id} == 24.04 \]\]' "${setup}"
grep -q 'build-noble-deps ${project_root}/.deps/noble' "${setup}"

build="${root}/.github/scripts/.build.zsh"
grep -Fq '.deps/noble;${project_root}/.deps' "${build}"
grep -Fq 'OBS_BUNDLE_DEPS_DIR:PATH="${project_root}/.deps/noble"' "${build}"
grep -Fq 'PKG_CONFIG_PATH="${project_root}/.deps/noble/lib/pkgconfig"' "${build}"
grep -Fq -- '-DCMAKE_PREFIX_PATH:PATH="${cmake_prefix}"' "${build}"

defaults="${root}/cmake/linux/defaults.cmake"
grep -q 'OBS_BUNDLE_DEPS_DIR' "${defaults}"
grep -q 'FOLLOW_SYMLINK_CHAIN' "${defaults}"
grep -q 'file(INSTALL' "${defaults}"
if grep -q 'DESTDIR' "${defaults}"; then
  echo 'file(INSTALL) already applies DESTDIR; a second prefix misplaces the libraries' >&2
  exit 1
fi
if grep -q 'install(FILES [^)]*FOLLOW_SYMLINK_CHAIN' "${defaults}"; then
  echo 'install(FILES) does not accept FOLLOW_SYMLINK_CHAIN on CMake 3.28' >&2
  exit 1
fi
grep -Fq '\$ORIGIN/../${CMAKE_INSTALL_LIBDIR}' "${defaults}"

cpack="${root}/cmake/linux/cpackconfig.cmake"
grep -q 'OBS_BUNDLE_DEPS_DIR' "${cpack}"
grep -q 'ldconfig' "${cpack}"

# Ubuntu 24.04 ships Qt 6.4. QMessageBox::setOption arrived in 6.6 and
# QCheckBox::checkStateChanged in 6.7. Newer Qt keeps the new calls.
grep -q 'QT_VERSION_CHECK(6, 6, 0)' "${root}/shared/qt/wrappers/qt-wrappers.cpp"
grep -q 'setOption' "${root}/shared/qt/wrappers/qt-wrappers.cpp"
grep -q 'QT_VERSION_CHECK(6, 6, 0)' "${root}/frontend/OBSApp.cpp"
grep -q 'QT_VERSION_CHECK(6, 7, 0)' "${root}/shared/qt/wrappers/qt-wrappers.hpp"
grep -q 'checkStateChanged' "${root}/shared/qt/wrappers/qt-wrappers.hpp"
grep -q 'stateChanged' "${root}/shared/qt/wrappers/qt-wrappers.hpp"
grep -q 'OBS_CHECKBOX_STATE_CHANGED' "${root}/shared/properties-view/properties-view.cpp"
grep -q 'OBS_CHECKBOX_STATE_CHANGED' "${root}/frontend/dialogs/OBSBasicTransform.cpp"
grep -q 'OBS_CHECKBOX_STATE_CHANGED' "${root}/frontend/settings/OBSBasicSettings.cpp"
# obs-websocket is an upstream submodule. The Qt 6.4 guard is applied at
# build time so the recorded submodule commit stays unchanged.
patch="${root}/build-aux/patches/obs-websocket-qt64.patch"
grep -q 'QT_VERSION_CHECK(6, 7, 0)' "${patch}"
grep -q 'stateChanged' "${patch}"
grep -q 'obs-websocket-qt64.patch' "${root}/.github/scripts/utils.zsh/setup_ubuntu"
# zsh rejects `if cmd && ! cmd { ... }`. Negation in these scripts uses then/fi.
if grep -n '&& !' "${root}/.github/scripts/utils.zsh/setup_ubuntu"; then
  echo 'zsh parse error: && ! before a brace body in setup_ubuntu' >&2
  exit 1
fi
git -C "${root}/plugins/obs-websocket" apply --check "${patch}"
grep -q 'QCheckBox::toggled' "${root}/frontend/dialogs/OBSYoutubeActions.cpp"
python3 "${root}/test/github/check-qt64-invoke.py"
# Qt 6.4 QString::arg has no std::string_view overload. Qt 6.10 accepts it.
legacy_row="${root}/frontend/plugin-manager/InstalledPluginRow.cpp"
if grep -n '\.arg(kLegacyPluginInfoLink)' "${legacy_row}"; then
  echo 'Qt 6.4: QString::arg does not take std::string_view' >&2
  exit 1
fi
grep -q 'QString::fromUtf8' "${legacy_row}"
grep -q 'kLegacyPluginInfoLink.data()' "${legacy_row}"

# QNativeInterface::QWaylandApplication arrived in Qt 6.5. Qt 6.4 still
# publishes the same Wayland display through QPlatformNativeInterface.
app="${root}/frontend/OBSApp.cpp"
if ! awk '
  /QT_VERSION_CHECK\(6, 5, 0\)/ { guard = 1 }
  /#else/ { guard = 0 }
  /QNativeInterface::QWaylandApplication/ {
    if (!guard) { found_bad = 1 }
    seen = 1
  }
  /#endif/ { guard = 0 }
  END { exit (seen && !found_bad) ? 0 : 1 }
' "${app}"; then
  echo 'Qt 6.4: QWaylandApplication needs a Qt 6.5 guard' >&2
  exit 1
fi
grep -q 'nativeResourceForIntegration("display")' "${app}"
grep -q 'QtGui/qpa/qplatformnativeinterface.h' "${app}"
# Ubuntu 24.04 ships the QPA header under QtGui/<version> and does not ship a
# private Qt CMake package. The build adds that directory itself.
qtcmake="${root}/frontend/cmake/ui-qt.cmake"
if grep -n 'GuiPrivate' "${qtcmake}"; then
  echo 'Ubuntu 24.04 has no private Qt CMake package' >&2
  exit 1
fi
grep -q 'qplatformnativeinterface.h' "${qtcmake}"
grep -q 'VERSION_LESS 6.5' "${qtcmake}"
grep -q 'target_include_directories' "${qtcmake}"

# The Flatpak export is earlier in XDG_DATA_DIRS and owns com.obsproject.Studio.
# A shared desktop id makes the dock show the upstream icon.
brand_desktop="${root}/frontend/cmake/linux/com.obsproject.Studio.desktop"
grep -q '^Name=FX Studio$' "${brand_desktop}"
grep -q '^Icon=fx-studio$' "${brand_desktop}"
grep -q '^StartupWMClass=fx-studio$' "${brand_desktop}"
grep -q '^Exec=fx-studio$' "${brand_desktop}"
if grep -q '^Exec=obs$' "${brand_desktop}"; then
  echo 'desktop file still launches the program as obs' >&2
  exit 1
fi
if ! grep -q 'fx-studio' "${root}/frontend/CMakeLists.txt"; then
  echo 'installed program is still named obs' >&2
  exit 1
fi
grep -F -q 'OUTPUT_NAME "$<IF:$<PLATFORM_ID:Windows>,obs64,fx-studio>"' "${root}/frontend/CMakeLists.txt"
grep -q 'CPACK_PACKAGE_EXECUTABLES "fx-studio"' "${root}/cmake/linux/cpackconfig.cmake"
grep -q 'setDesktopFileName("fx-studio")' "${root}/frontend/OBSApp.cpp"
grep -q 'fromTheme("fx-studio"' "${root}/frontend/OBSApp.cpp"
grep -q 'fx-studio.desktop' "${root}/frontend/cmake/os-linux.cmake"
grep -q 'RENAME fx-studio.png' "${root}/frontend/cmake/os-linux.cmake"
if grep -q 'RENAME com.obsproject.Studio' "${root}/frontend/cmake/os-linux.cmake"; then
  echo 'icon name still collides with the Flatpak' >&2
  exit 1
fi
grep -q 'FX Studio' "${root}/frontend/widgets/OBSBasic.cpp"

echo 'ubuntu noble package ok'

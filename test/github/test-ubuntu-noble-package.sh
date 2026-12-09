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

echo 'ubuntu noble package ok'

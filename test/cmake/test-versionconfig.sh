#!/usr/bin/env bash
# Checks that an untagged commit still configures, and that a version tag wins.
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
versionconfig="${root}/cmake/common/versionconfig.cmake"
work=$(mktemp -d)
trap 'rm -rf "${work}"' EXIT

export GIT_AUTHOR_NAME=version-test
export GIT_AUTHOR_EMAIL=version-test@example.com
export GIT_COMMITTER_NAME=version-test
export GIT_COMMITTER_EMAIL=version-test@example.com

cmake_lists() {
  cat > "${1}/CMakeLists.txt" << EOF
cmake_minimum_required(VERSION 3.28)
set(_obs_default_version "0" "0" "1")
set(_obs_release_candidate 0)
set(_obs_beta 0)
include("${versionconfig}")
project(obs-studio VERSION \${OBS_VERSION_CANONICAL})
file(WRITE "\${CMAKE_BINARY_DIR}/version.txt" "\${OBS_VERSION_CANONICAL}")
file(WRITE "\${CMAKE_BINARY_DIR}/tag.txt" "\${OBS_VERSION_TAG}")
EOF
}

configure() {
  local src=$1
  local build=$2
  cmake -S "${src}" -B "${build}" > "${build}.log" 2>&1
}

expect_version() {
  local build=$1
  local want=$2
  local got
  got=$(tr -d '[:space:]' < "${build}/version.txt")
  if [[ "${got}" != "${want}" ]]; then
    echo "expected ${want}, got ${got}" >&2
    exit 1
  fi
}

expect_tag() {
  local build=$1
  local want=$2
  local got
  got=$(tr -d '[:space:]' < "${build}/tag.txt")
  if [[ "${got}" != "${want}" ]]; then
    echo "expected tag ${want}, got ${got}" >&2
    exit 1
  fi
}

untagged="${work}/untagged"
mkdir -p "${untagged}"
git -C "${untagged}" init -q
git -C "${untagged}" commit -q --allow-empty -m init
cmake_lists "${untagged}"
configure "${untagged}" "${work}/build-untagged"
expect_version "${work}/build-untagged" "0.0.1"
expect_tag "${work}/build-untagged" ""

tagged="${work}/tagged"
mkdir -p "${tagged}"
git -C "${tagged}" init -q
git -C "${tagged}" commit -q --allow-empty -m init
git -C "${tagged}" tag 33.0.1
cmake_lists "${tagged}"
configure "${tagged}" "${work}/build-tagged"
expect_version "${work}/build-tagged" "33.0.1"
expect_tag "${work}/build-tagged" ""

vtag="${work}/vtag"
mkdir -p "${vtag}"
git -C "${vtag}" init -q
git -C "${vtag}" commit -q --allow-empty -m init
git -C "${vtag}" tag v0.0.3
cmake_lists "${vtag}"
configure "${vtag}" "${work}/build-vtag"
expect_version "${work}/build-vtag" "0.0.1"
expect_tag "${work}/build-vtag" "v0.0.3"

echo "versionconfig ok"

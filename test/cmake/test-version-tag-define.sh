#!/usr/bin/env bash
# The status-bar macro must be a C string for both a v-tag and an empty tag.
set -euo pipefail

work=$(mktemp -d)
trap 'rm -rf "${work}"' EXIT

cat > "${work}/sample.c" <<'EOF'
#ifndef OBS_VERSION_TAG
#define OBS_VERSION_TAG ""
#endif
const char *tag = OBS_VERSION_TAG;
int main(void) { return tag[0] == '\0'; }
EOF

configure_and_build() {
  local name=$1
  local value=$2
  local src="${work}/${name}"
  mkdir -p "${src}"
  cp "${work}/sample.c" "${src}/sample.c"
  cat > "${src}/CMakeLists.txt" <<EOF
cmake_minimum_required(VERSION 3.28)
project(tagdef C)
set(OBS_VERSION_TAG "${value}")
add_executable(sample sample.c)
set_source_files_properties(
  sample.c
  PROPERTIES COMPILE_DEFINITIONS OBS_VERSION_TAG="\${OBS_VERSION_TAG}"
)
EOF
  cmake -S "${src}" -B "${src}/build" -G "Unix Makefiles" > "${src}/cmake.log"
  cmake --build "${src}/build" > "${src}/build.log"
}

configure_and_build vtag "v0.0.3"
configure_and_build empty ""

if ! grep -F -q -- '-DOBS_VERSION_TAG=\"v0.0.3\"' "${work}/vtag/build/CMakeFiles/sample.dir/build.make"; then
  echo "v0.0.3 was not passed as a C string" >&2
  exit 1
fi
if ! grep -F -q -- '-DOBS_VERSION_TAG=\"\"' "${work}/empty/build/CMakeFiles/sample.dir/build.make"; then
  echo "empty tag was not passed as a C string" >&2
  exit 1
fi

if "${work}/vtag/build/sample"; then
  :
else
  echo "v0.0.3 tag looked empty" >&2
  exit 1
fi
if "${work}/empty/build/sample"; then
  echo "empty tag looked non-empty" >&2
  exit 1
fi

echo "version tag define ok"

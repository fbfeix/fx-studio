#!/usr/bin/env bash
# A refused TCP connect must not look open. DroidCam otherwise logs
# send(/video) failed after the phone has already rejected the socket.
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
src="${root}/plugins/third-party/droidcam-obs/src"
patch_file="${root}/build-aux/patches/droidcam-connect-so-error.patch"
work=$(mktemp -d)
trap 'rm -rf "${work}"' EXIT

mkdir -p "${work}/src"
cp "${src}/net.cc" "${work}/src/net.cc"
patch -d "${work}" -p1 --batch < "${patch_file}"

g++ -std=c++17 -I "${root}/test/droidcam/stub" -I "${src}" \
  -o "${work}/connect-refused" \
  "${root}/test/droidcam/connect-refused.cpp" \
  "${root}/test/droidcam/blog-stub.c" \
  "${work}/src/net.cc"

"${work}/connect-refused"

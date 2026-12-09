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

echo 'ubuntu noble package ok'

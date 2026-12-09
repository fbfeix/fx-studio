#!/usr/bin/env bash
# Installer files keep stable names, whatever the commit hash in the artifact directory is.
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
script="${root}/.github/scripts/publish-installers.sh"

work=$(mktemp -d)
trap 'rm -rf "${work}"' EXIT

src="${work}/artifacts"
out="${work}/out"
mkdir -p \
  "${src}/obs-studio-ubuntu-24.04-x86_64-abc123def" \
  "${src}/obs-studio-ubuntu-24.04-x86_64-abc123def-dbgsym" \
  "${src}/obs-studio-ubuntu-26.04-x86_64-abc123def" \
  "${src}/obs-studio-ubuntu-26.04-x86_64-abc123def-dbgsym" \
  "${src}/obs-studio-macos-arm64-abc123def" \
  "${src}/obs-studio-macos-x86_64-abc123def"
echo deb24 > "${src}/obs-studio-ubuntu-24.04-x86_64-abc123def/obs-studio-0.0.0-x86_64-ubuntu-gnu.deb"
echo deb26 > "${src}/obs-studio-ubuntu-26.04-x86_64-abc123def/obs-studio-0.0.0-x86_64-ubuntu-gnu.deb"
echo ddeb > "${src}/obs-studio-ubuntu-24.04-x86_64-abc123def-dbgsym/obs-studio-0.0.0-x86_64-ubuntu-gnu-dbgsym.ddeb"
echo ddeb26 > "${src}/obs-studio-ubuntu-26.04-x86_64-abc123def-dbgsym/obs-studio-0.0.0-x86_64-ubuntu-gnu-dbgsym.ddeb"
echo apple > "${src}/obs-studio-macos-arm64-abc123def/obs-studio-0.0.0-macos-apple.dmg"
echo intel > "${src}/obs-studio-macos-x86_64-abc123def/obs-studio-0.0.0-macos-intel.dmg"

bash "${script}" "${src}" "${out}"

[[ $(cat "${out}/OBS-Studio-Ubuntu-24.04-x86_64.deb") == deb24 ]]
[[ $(cat "${out}/OBS-Studio-Ubuntu-26.04-x86_64.deb") == deb26 ]]
[[ $(cat "${out}/OBS-Studio-macOS-Apple.dmg") == apple ]]
[[ $(cat "${out}/OBS-Studio-macOS-Intel.dmg") == intel ]]
[[ ! -e "${out}/OBS-Studio-Ubuntu-24.04-x86_64-dbgsym.ddeb" ]]
[[ ! -e "${out}/OBS-Studio-Ubuntu-26.04-x86_64-dbgsym.ddeb" ]]

ubuntu_only="${work}/ubuntu-only"
ubuntu_out="${work}/ubuntu-out"
mkdir -p "${ubuntu_only}/obs-studio-ubuntu-24.04-x86_64-fff"
echo deb > "${ubuntu_only}/obs-studio-ubuntu-24.04-x86_64-fff/obs-studio-0.0.1-x86_64-ubuntu-gnu.deb"
bash "${script}" "${ubuntu_only}" "${ubuntu_out}"
[[ $(cat "${ubuntu_out}/OBS-Studio-Ubuntu-24.04-x86_64.deb") == deb ]]
[[ ! -e "${ubuntu_out}/OBS-Studio-Ubuntu-26.04-x86_64.deb" ]]
[[ ! -e "${ubuntu_out}/OBS-Studio-macOS-Apple.dmg" ]]

if bash "${script}" "${work}/empty" "${work}/empty-out"; then
  echo 'empty input should fail' >&2
  exit 1
fi

echo 'publish installers ok'

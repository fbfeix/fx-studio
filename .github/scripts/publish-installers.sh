#!/usr/bin/env bash
# Copy the Ubuntu deb and the macOS disk images to stable installer names.
# With PUBLISH=1, replace the prerelease tagged "installer".
set -euo pipefail

# The app compares this file with its own commit. The package version does
# not change, so apt cannot see a newer build without it.
write_update_manifest() {
  local dest=$1
  local commit=${FX_UPDATE_COMMIT:-${GITHUB_SHA:-}}
  local sha24=""
  local sha26=""
  if [[ ! ${commit} =~ ^[0-9a-fA-F]{40}$ ]]; then
    commit=""
  else
    commit=$(printf '%s' "${commit}" | tr '[:upper:]' '[:lower:]')
  fi
  if [[ -f ${dest}/OBS-Studio-Ubuntu-24.04-x86_64.deb ]]; then
    sha24=$(sha256sum "${dest}/OBS-Studio-Ubuntu-24.04-x86_64.deb" | awk 'NR==1 {print $1}')
  fi
  if [[ -f ${dest}/OBS-Studio-Ubuntu-26.04-x86_64.deb ]]; then
    sha26=$(sha256sum "${dest}/OBS-Studio-Ubuntu-26.04-x86_64.deb" | awk 'NR==1 {print $1}')
  fi
  python3 - "${dest}/fx-studio-update.json" "${commit}" "${sha24}" "${sha26}" <<'PY'
import json
import sys

path, commit, sha24, sha26 = sys.argv[1:]
url24 = "https://github.com/fbfeix/fx-studio/releases/download/installer/OBS-Studio-Ubuntu-24.04-x86_64.deb"
url26 = "https://github.com/fbfeix/fx-studio/releases/download/installer/OBS-Studio-Ubuntu-26.04-x86_64.deb"
doc = {"commit": commit}
if sha24:
    doc["ubuntu-24.04"] = {"url": url24, "sha256": sha24}
if sha26:
    doc["ubuntu-26.04"] = {"url": url26, "sha256": sha26}
with open(path, "w", encoding="utf-8") as handle:
    json.dump(doc, handle, indent=2)
    handle.write("\n")
PY
}

collect_installers() {
  local src=$1
  local dest=$2
  mkdir -p "${dest}"
  shopt -s nullglob
  local copied=0
  copy_first() {
    local pattern=$1
    local target=$2
    local matches=(${pattern})
    if ((${#matches[@]} > 0)); then
      cp -f "${matches[0]}" "${target}"
      copied=1
    fi
  }
  copy_first "${src}/obs-studio-ubuntu-24.04-x86_64-*/obs-studio-*-x86_64-ubuntu-gnu.deb" \
    "${dest}/OBS-Studio-Ubuntu-24.04-x86_64.deb"
  copy_first "${src}/obs-studio-ubuntu-26.04-x86_64-*/obs-studio-*-x86_64-ubuntu-gnu.deb" \
    "${dest}/OBS-Studio-Ubuntu-26.04-x86_64.deb"
  copy_first "${src}/obs-studio-macos-arm64-*/obs-studio-*-macos-apple.dmg" \
    "${dest}/OBS-Studio-macOS-Apple.dmg"
  copy_first "${src}/obs-studio-macos-x86_64-*/obs-studio-*-macos-intel.dmg" \
    "${dest}/OBS-Studio-macOS-Intel.dmg"
  if ((copied == 0)); then
    echo 'no installer artifacts found' >&2
    return 1
  fi
  write_update_manifest "${dest}"
}

publish_release() {
  local dir=$1
  local tag=installer
  local notes
  notes="$(
    cat <<'EOF'
Ubuntu 24.04: install the deb with `sudo apt install ./OBS-Studio-Ubuntu-24.04-x86_64.deb`.
Ubuntu 26.04: install the deb with `sudo apt install ./OBS-Studio-Ubuntu-26.04-x86_64.deb`.

macOS: open the disk image for your Mac (Apple for Apple silicon, Intel for Intel) and drag OBS to Applications. This build is ad-hoc signed and not notarized. After the first refusal, allow it in System Settings under Privacy & Security, or run `xattr -dr com.apple.quarantine /Applications/OBS.app`.
EOF
  )"
  if gh release view "${tag}" >/dev/null 2>&1; then
    gh release delete "${tag}" --yes --cleanup-tag
  fi
  gh release create "${tag}" \
    --prerelease \
    --target "${GITHUB_SHA}" \
    --title "Installer" \
    --notes "${notes}" \
    "${dir}"/*
}

src=${1:-.}
dest=${2:-installers}
collect_installers "${src}" "${dest}"
if [[ ${PUBLISH:-} == 1 ]]; then
  publish_release "${dest}"
fi

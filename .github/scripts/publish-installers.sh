#!/usr/bin/env bash
# Copy the Ubuntu deb and the macOS disk images to stable installer names.
# With PUBLISH=1, upload them onto an existing vMAJOR.MINOR.PATCH tag.
# A push to master does not publish, and the installer tag is left alone.
set -euo pipefail

# FX_RELEASE_TAG overrides the pushed tag. Anything else, including the
# floating installer tag, is refused before a manifest is written.
release_tag() {
  local tag=${FX_RELEASE_TAG:-${GITHUB_REF_NAME:-}}
  if [[ ! ${tag} =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    echo "refusing release tag: ${tag:-<empty>}" >&2
    return 1
  fi
  printf '%s\n' "${tag}"
}

# The app compares this file with its own commit. The package version does
# not change, so apt cannot see a newer build without it.
write_update_manifest() {
  local dest=$1
  local tag
  tag=$(release_tag) || return 1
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
  python3 - "${dest}/fx-studio-update.json" "${commit}" "${sha24}" "${sha26}" "${tag}" <<'PY'
import json
import re
import sys

path, commit, sha24, sha26, tag = sys.argv[1:]
if re.fullmatch(r"v[0-9]+\.[0-9]+\.[0-9]+", tag) is None:
    raise SystemExit("refusing release tag")
base = "https://github.com/fbfeix/fx-studio/releases/download/" + tag + "/"
doc = {"commit": commit}
if sha24:
    doc["ubuntu-24.04"] = {"url": base + "OBS-Studio-Ubuntu-24.04-x86_64.deb", "sha256": sha24}
if sha26:
    doc["ubuntu-26.04"] = {"url": base + "OBS-Studio-Ubuntu-26.04-x86_64.deb", "sha256": sha26}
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

release_notes() {
  local tag
  tag=$(release_tag) || return 1
  cat <<EOF | sed "s/__TAG__/${tag}/g"
FX Studio: https://fx-base.dev/solutions/fx-studio
Install: https://fbfeix.github.io/fx-studio/install.html

Ubuntu 24.04. The Debian package version stays 1:0.0.1, so apt needs --reinstall. Do not install the Ubuntu 26.04 package on Ubuntu 24.04. Quit FX Studio and start it again. The window title shows __TAG__.

\`\`\`bash
curl -fL -o /tmp/OBS-Studio-Ubuntu-24.04-x86_64.deb https://github.com/fbfeix/fx-studio/releases/download/__TAG__/OBS-Studio-Ubuntu-24.04-x86_64.deb
sudo apt install --reinstall /tmp/OBS-Studio-Ubuntu-24.04-x86_64.deb
\`\`\`

Ubuntu 26.04:

\`\`\`bash
curl -fL -o /tmp/OBS-Studio-Ubuntu-26.04-x86_64.deb https://github.com/fbfeix/fx-studio/releases/download/__TAG__/OBS-Studio-Ubuntu-26.04-x86_64.deb
sudo apt install --reinstall /tmp/OBS-Studio-Ubuntu-26.04-x86_64.deb
\`\`\`

macOS: open the disk image for your Mac (Apple for Apple silicon, Intel for Intel) and drag FX Studio to Applications. The file is named OBS.app. This build is ad-hoc signed and not notarized. After the first refusal, allow it in System Settings under Privacy & Security, or run \`xattr -dr com.apple.quarantine /Applications/OBS.app\`.
EOF
}

publish_release() {
  local dir=$1
  local tag
  tag=$(release_tag) || return 1
  if [[ -z ${GITHUB_REPOSITORY:-} || -z ${GITHUB_SHA:-} ]]; then
    echo 'publish needs GITHUB_REPOSITORY and GITHUB_SHA' >&2
    return 1
  fi
  local notes
  notes=$(release_notes) || return 1
  # The tag already exists because it was pushed. --verify-tag refuses to
  # create one. An existing release is updated in place, so the tag stays.
  if gh release view "${tag}" --repo "${GITHUB_REPOSITORY}" >/dev/null 2>&1; then
    gh release edit "${tag}" --repo "${GITHUB_REPOSITORY}" --notes "${notes}"
    gh release upload "${tag}" --repo "${GITHUB_REPOSITORY}" --clobber "${dir}"/*
  else
    gh release create "${tag}" \
      --repo "${GITHUB_REPOSITORY}" \
      --verify-tag \
      --target "${GITHUB_SHA}" \
      --title "${tag}" \
      --notes "${notes}" \
      "${dir}"/*
  fi
}

if [[ ${BASH_SOURCE[0]} == "$0" ]]; then
  src=${1:-.}
  dest=${2:-installers}
  collect_installers "${src}" "${dest}"
  if [[ ${PUBLISH:-} == 1 ]]; then
    publish_release "${dest}"
  fi
fi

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

export FX_UPDATE_COMMIT=0123456789abcdef0123456789abcdef01234567
bash "${script}" "${src}" "${out}"

[[ $(cat "${out}/OBS-Studio-Ubuntu-24.04-x86_64.deb") == deb24 ]]
[[ $(cat "${out}/OBS-Studio-Ubuntu-26.04-x86_64.deb") == deb26 ]]
[[ $(cat "${out}/OBS-Studio-macOS-Apple.dmg") == apple ]]
[[ $(cat "${out}/OBS-Studio-macOS-Intel.dmg") == intel ]]
[[ ! -e "${out}/OBS-Studio-Ubuntu-24.04-x86_64-dbgsym.ddeb" ]]
[[ ! -e "${out}/OBS-Studio-Ubuntu-26.04-x86_64-dbgsym.ddeb" ]]

url24=$(python3 - "${root}/frontend/utility/LinuxUpdate.hpp" <<'PY'
import re, sys
text = open(sys.argv[1], encoding="utf-8").read()
match = re.search(r'kLinuxUpdateUbuntu2404Url\s*=\s*"([^"]+)"', text)
print(match.group(1) if match else "")
PY
)
url26=$(python3 - "${root}/frontend/utility/LinuxUpdate.hpp" <<'PY'
import re, sys
text = open(sys.argv[1], encoding="utf-8").read()
match = re.search(r'kLinuxUpdateUbuntu2604Url\s*=\s*"([^"]+)"', text)
print(match.group(1) if match else "")
PY
)
[[ -n ${url24} && -n ${url26} ]]
python3 - "${out}/fx-studio-update.json" "${url24}" "${url26}" "${out}/OBS-Studio-Ubuntu-24.04-x86_64.deb" \
	"${out}/OBS-Studio-Ubuntu-26.04-x86_64.deb" <<'PY'
import hashlib, json, sys
path, url24, url26, deb24, deb26 = sys.argv[1:]
doc = json.load(open(path, encoding="utf-8"))
if doc["commit"] != "0123456789abcdef0123456789abcdef01234567":
    raise SystemExit("update manifest commit")
if doc["ubuntu-24.04"]["url"] != url24 or doc["ubuntu-26.04"]["url"] != url26:
    raise SystemExit("update manifest url")
for key, deb in (("ubuntu-24.04", deb24), ("ubuntu-26.04", deb26)):
    digest = hashlib.sha256(open(deb, "rb").read()).hexdigest()
    if doc[key]["sha256"] != digest:
        raise SystemExit("update manifest sha256")
PY

ubuntu_only="${work}/ubuntu-only"
ubuntu_out="${work}/ubuntu-out"
mkdir -p "${ubuntu_only}/obs-studio-ubuntu-24.04-x86_64-fff"
echo deb > "${ubuntu_only}/obs-studio-ubuntu-24.04-x86_64-fff/obs-studio-0.0.1-x86_64-ubuntu-gnu.deb"
bash "${script}" "${ubuntu_only}" "${ubuntu_out}"
[[ $(cat "${ubuntu_out}/OBS-Studio-Ubuntu-24.04-x86_64.deb") == deb ]]
[[ ! -e "${ubuntu_out}/OBS-Studio-Ubuntu-26.04-x86_64.deb" ]]
[[ ! -e "${ubuntu_out}/OBS-Studio-macOS-Apple.dmg" ]]
python3 - "${ubuntu_out}/fx-studio-update.json" <<'PY'
import json, sys
doc = json.load(open(sys.argv[1], encoding="utf-8"))
if doc["commit"] != "0123456789abcdef0123456789abcdef01234567":
    raise SystemExit("ubuntu-only commit")
if "ubuntu-24.04" not in doc or "ubuntu-26.04" in doc:
    raise SystemExit("ubuntu-only packages")
PY

bad="${work}/bad"
bad_out="${work}/bad-out"
mkdir -p "${bad}/obs-studio-ubuntu-24.04-x86_64-bad"
echo deb > "${bad}/obs-studio-ubuntu-24.04-x86_64-bad/obs-studio-0.0.1-x86_64-ubuntu-gnu.deb"
FX_UPDATE_COMMIT=zzzz bash "${script}" "${bad}" "${bad_out}"
python3 - "${bad_out}/fx-studio-update.json" <<'PY'
import json, sys
doc = json.load(open(sys.argv[1], encoding="utf-8"))
if doc["commit"] != "":
    raise SystemExit("bad commit stored")
if "ubuntu-24.04" not in doc:
    raise SystemExit("bad commit dropped package")
PY

if bash "${script}" "${work}/empty" "${work}/empty-out"; then
  echo 'empty input should fail' >&2
  exit 1
fi
[[ ! -e "${work}/empty-out/fx-studio-update.json" ]]

echo 'publish installers ok'

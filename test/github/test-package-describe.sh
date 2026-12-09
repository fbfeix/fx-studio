#!/usr/bin/env bash
# A missing version tag must not leak into the package file name.
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
script="${root}/.github/scripts/package-ubuntu"

if ! grep -F -q 'git describe --tags --long 2>/dev/null || true' "${script}"; then
  echo 'package-ubuntu still lets git describe fail without a fallback' >&2
  exit 1
fi

parse_description() {
  local git_description=$1
  local commit_version=0.0.0
  local commit_distance=0
  local commit_hash=
  if [[ ${git_description} =~ ^(.+)-([0-9]+)-g([0-9a-f]+)$ ]]; then
    commit_version=${BASH_REMATCH[1]}
    commit_distance=${BASH_REMATCH[2]}
    commit_hash=${BASH_REMATCH[3]}
  fi
  printf '%s|%s|%s\n' "${commit_version}" "${commit_distance}" "${commit_hash}"
}

expect() {
  local got=$1
  local want=$2
  if [[ ${got} != "${want}" ]]; then
    echo "expected ${want}, got ${got}" >&2
    exit 1
  fi
}

expect "$(parse_description '')" '0.0.0|0|'
expect "$(parse_description '33.0.1-64-g4a6b0d465')" '33.0.1|64|4a6b0d465'
expect "$(parse_description '33.0.1-0-gabcdef')" '33.0.1|0|abcdef'
expect "$(parse_description '33.0.1-rc1-0-gabc')" '33.0.1-rc1|0|abc'

work=$(mktemp -d)
trap 'rm -rf "${work}"' EXIT
export GIT_AUTHOR_NAME=version-test GIT_AUTHOR_EMAIL=version-test@example.com
export GIT_COMMITTER_NAME=version-test GIT_COMMITTER_EMAIL=version-test@example.com
git -C "${work}" init -q
git -C "${work}" commit -q --allow-empty -m init
described="$(git -C "${work}" describe --tags --long 2>/dev/null || true)"
expect "$(parse_description "${described}")" '0.0.0|0|'

echo 'package describe ok'

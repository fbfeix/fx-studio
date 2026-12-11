#!/usr/bin/env python3
"""A v-tag must not take the Apple export path. This fork has no team ID."""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def patterns():
    texts = [
        (ROOT / ".github/workflows/build-project.yaml").read_text(encoding="utf-8"),
        (ROOT / ".github/scripts/build-macos").read_text(encoding="utf-8"),
    ]
    found = []
    for text in texts:
        found.extend(re.findall(r"GITHUB_REF_NAME\} =~ (.+?) \]\]", text))
    return found


def main():
    found = patterns()
    if len(found) != 2:
        raise SystemExit(f"expected 2 version-tag checks, found {len(found)}")
    checks = {
        "v0.0.2": False,
        "installer": False,
        "master": False,
        "32.0.1": True,
        "32.0.1-rc1": True,
        "32.0.1-beta2": True,
    }
    for pattern in found:
        compiled = re.compile(pattern)
        for ref, should_match in checks.items():
            matched = compiled.search(ref) is not None
            if matched != should_match:
                raise SystemExit(f"{pattern!r} on {ref}: matched={matched}")
    print("macos tag build ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())

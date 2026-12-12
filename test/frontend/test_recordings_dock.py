#!/usr/bin/env python3
"""Recordings can be previewed and renamed without touching the package version."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def require_key(locale, key):
    for line in read(locale).splitlines():
        if line.startswith(key + "="):
            return
    raise SystemExit(f"{locale} is missing {key}")


def main():
    header = read("frontend/utility/vertical/VerticalModel.hpp")
    if "RenameRecordingTake" not in header:
        raise SystemExit("recordings cannot be renamed")

    dock = read("frontend/docks/RecordingsDock.cpp")
    if "RenameRecordingTake" not in dock:
        raise SystemExit("the recordings list has no rename action")
    if "ffmpeg" not in dock or "setPixmap" not in dock:
        raise SystemExit("recordings have no preview image")

    for locale in ("frontend/data/locale/en-US.ini", "frontend/data/locale/de-DE.ini"):
        for key in (
            "Basic.Recordings.Rename",
            "Basic.Recordings.RenameTitle",
            "Basic.Recordings.RenamePrompt",
            "Basic.Recordings.RenameInvalid",
            "Basic.Recordings.RenameConflict",
            "Basic.Recordings.RenameFailed",
        ):
            require_key(locale, key)

    workflow = read(".github/workflows/push.yaml")
    if "test/frontend/test_recordings_dock.py" not in workflow:
        raise SystemExit("recording preview check is not on master")
    if "test/theme/test_dock_contrast.py" not in workflow:
        raise SystemExit("dock icon check is not on master")

    print("recordings dock ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())

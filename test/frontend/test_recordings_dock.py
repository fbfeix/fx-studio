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
    if "copyPromptButton" not in dock or "icon-copy" not in dock or "copy->setText" in dock:
        raise SystemExit("copy is not an icon button")
    if "copy->setMenu" in dock or "copy->setPopupMode" in dock:
        raise SystemExit("the copy menu arrow hangs under the icon")
    if "copyPromptArrow" not in dock or "icon-collapse" not in dock:
        raise SystemExit("the copy arrow is not beside the icon")
    if "setProperty(QStringLiteral" in dock:
        raise SystemExit("setProperty needs a C string for the property name")
    if "deleteRecordingButton" not in dock or "icon-trash" not in dock:
        raise SystemExit("delete is not an icon button")
    if "openRecordingButton" not in dock or "icon-media-play" not in dock:
        raise SystemExit("the recording cannot be opened from the card")
    if "moreRecordingButton" not in dock or "icon-dots" not in dock:
        raise SystemExit("rename is not in the more menu")
    if ": 112" not in dock or ": 63" not in dock:
        raise SystemExit("the preview is still the cramped thumbnail")
    if 'label + QStringLiteral(" · ") + FormatBytes' in dock:
        raise SystemExit("the size is still written on a button")
    if "recordingDetailsButton" not in dock or "recordingDetails" not in dock:
        raise SystemExit("recordings have no larger details window")

    theme = read("frontend/data/themes/Yami.obt")
    light = read("frontend/data/themes/Yami_Light.ovt")
    if ".icon-collapse" not in theme or ".icon-collapse" not in light:
        raise SystemExit("the copy arrow icon is missing from a theme")
    if ".icon-dots" not in theme or ".icon-dots" not in light:
        raise SystemExit("the more icon is missing from a theme")
    if ".icon-copy" not in theme or ".icon-copy" not in light:
        raise SystemExit("the copy icon is missing from a theme")
    for icon in (
        "frontend/data/themes/Dark/copy.svg",
        "frontend/data/themes/Light/copy.svg",
    ):
        if not (ROOT / icon).is_file():
            raise SystemExit(f"missing {icon}")

    for locale in ("frontend/data/locale/en-US.ini", "frontend/data/locale/de-DE.ini"):
        for key in (
            "Basic.Recordings.Details",
            "Basic.Recordings.DetailsTitle",
            "Basic.Recordings.DetailsHint",
            "Basic.Recordings.Audio",
            "Basic.Recordings.Open",
            "Basic.Recordings.More",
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

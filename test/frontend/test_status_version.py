#!/usr/bin/env python3
"""The status bar and the about box show the v-tag, not the package version."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def main():
    ui = read("frontend/forms/StatusBarWidget.ui")
    if 'name="versionTag"' not in ui:
        raise SystemExit("status bar has no version tag")
    message_at = ui.find('name="messageFrame"')
    tag_at = ui.find('name="versionTag"')
    product_at = ui.find('name="productName"')
    if product_at < 0 or tag_at < 0 or message_at < 0:
        raise SystemExit("status bar is missing the product name or the version tag")
    if not (product_at < tag_at < message_at):
        raise SystemExit("FX Studio is not left of the version tag")
    if 'notr="true">FX Studio<' not in ui:
        raise SystemExit("status bar does not name FX Studio")

    bar = read("frontend/widgets/OBSBasicStatusBar.cpp")
    if "OBS_VERSION_TAG" not in bar or "versionTag" not in bar:
        raise SystemExit("status bar does not show OBS_VERSION_TAG")
    if 'if constexpr (OBS_VERSION_TAG[0] == \'\\0\')' not in bar:
        raise SystemExit("status bar leaves a dead branch for the compiler")

    about = read("frontend/dialogs/OBSAbout.cpp")
    if "OBS_VERSION_TAG" not in about:
        raise SystemExit("about box does not show OBS_VERSION_TAG")
    if 'if constexpr (OBS_VERSION_TAG[0] != \'\\0\')' not in about:
        raise SystemExit("about box leaves a dead branch for the compiler")

    version = read("libobs/obsversion.c.in")
    header = read("libobs/obsversion.h")
    if "OBS_VERSION_TAG" not in version or "OBS_VERSION_TAG" not in header:
        raise SystemExit("version tag is not embedded")

    cmake = read("cmake/common/versionconfig.cmake")
    if "OBS_VERSION_TAG" not in cmake:
        raise SystemExit("cmake does not read the version tag")

    basic = read("frontend/widgets/OBSBasic.cpp")
    title = basic.split("void OBSBasic::UpdateTitleBar()", 1)[1].split("\nvoid ", 1)[0]
    if "GetVersionString" in title:
        raise SystemExit("window title still shows the package version")
    if "OBS_VERSION_TAG" not in title:
        raise SystemExit("window title does not show the version tag")
    if "if constexpr (OBS_VERSION_TAG[0] != '\\0')" not in title:
        raise SystemExit("window title leaves a dead branch for the compiler")

    listed = read("frontend/CMakeLists.txt")
    if "widgets/OBSBasic.cpp" not in listed.split("set_source_files_properties(", 1)[1].split(")", 1)[0]:
        raise SystemExit("window title is not compiled with the version tag")

    print("status version tag ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())

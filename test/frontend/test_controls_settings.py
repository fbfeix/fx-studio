#!/usr/bin/env python3
"""Settings stays in the File menu and leaves the controls dock."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CONTROLS_UI = ROOT / "frontend" / "forms" / "OBSBasicControls.ui"
CONTROLS_CPP = ROOT / "frontend" / "widgets" / "OBSBasicControls.cpp"
CONTROLS_HPP = ROOT / "frontend" / "widgets" / "OBSBasicControls.hpp"
MAIN_CPP = ROOT / "frontend" / "widgets" / "OBSBasic.cpp"
MAIN_UI = ROOT / "frontend" / "forms" / "OBSBasic.ui"


def main():
    controls_ui = CONTROLS_UI.read_text(encoding="utf-8")
    if 'name="settingsButton"' in controls_ui:
        raise SystemExit("controls dock still has the settings button")

    for path in (CONTROLS_CPP, CONTROLS_HPP, MAIN_CPP):
        text = path.read_text(encoding="utf-8")
        if "settingsButton" in text or "SettingsButtonClicked" in text:
            raise SystemExit(f"{path.relative_to(ROOT)} still wires the dock settings button")

    menu = MAIN_UI.read_text(encoding="utf-8")
    if 'name="action_Settings"' not in menu:
        raise SystemExit("file menu no longer has settings")

    print("settings stays in the file menu")
    return 0


if __name__ == "__main__":
    sys.exit(main())

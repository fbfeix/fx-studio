#!/usr/bin/env python3
"""FX Studio names itself, drops sponsorship, and stacks the two docks."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def about_info(locale):
    for line in read(locale).splitlines():
        if line.startswith("About.Info="):
            return line
    raise SystemExit(f"{locale} has no About.Info")


def main():
    about_ui = read("frontend/forms/OBSAbout.ui")
    if 'notr="true">FX Studio<' not in about_ui:
        raise SystemExit("about box does not name FX Studio")
    if 'notr="true">OBS Studio<' in about_ui:
        raise SystemExit("about box still names OBS Studio")
    if "fx-studio.svg" not in about_ui:
        raise SystemExit("about box still uses the plain OBS logo")

    about_cpp = read("frontend/dialogs/OBSAbout.cpp")
    if "patreon" in about_cpp.lower() or "obsproject.com/contribute" in about_cpp:
        raise SystemExit("about box still loads sponsors")
    if "About.Donate" in about_cpp or "About.Contribute" in about_cpp:
        raise SystemExit("about box still offers a contribution")
    if "textBrowser->hide()" not in about_cpp:
        raise SystemExit("about page still keeps the sponsor list")

    for locale in ("frontend/data/locale/en-US.ini", "frontend/data/locale/de-DE.ini"):
        info = about_info(locale)
        if "FX Studio" not in info:
            raise SystemExit(f"{locale} about text does not name FX Studio")
        if "OBS Project" in info or "OBS-Projekt" in info:
            raise SystemExit(f"{locale} about text still asks for sponsorship")

    readme = read("README.rst")
    if not readme.startswith("FX Studio\n"):
        raise SystemExit("readme is still the OBS Studio readme")
    lowered = readme.lower()
    for banned in ("patreon", "opencollective", "paypal"):
        if banned in lowered:
            raise SystemExit(f"readme still mentions {banned}")
    if "not sponsored" not in lowered:
        raise SystemExit("readme does not say the project is not sponsored")

    ui = read("frontend/forms/OBSBasic.ui")
    start = ui.find('name="horizontalLayout_4"')
    end = ui.find('name="verticalSpacer"', start)
    block = ui[start:end]
    add_at = block.find('name="transitionAdd"')
    spacer_at = block.find('name="horizontalSpacer"')
    if add_at < 0 or spacer_at < 0 or add_at > spacer_at:
        raise SystemExit("transition icons are pushed to the right")

    basic = read("frontend/widgets/OBSBasic.cpp")
    docks = read("frontend/widgets/OBSBasic_Docks.cpp")
    header = read("frontend/widgets/OBSBasic.hpp")
    if "void StackTransitionsAboveControls();" not in header:
        raise SystemExit("dock stack is not a layout method")
    if basic.count("StackTransitionsAboveControls()") < 2:
        raise SystemExit("saved layouts stay side by side")
    if "StackTransitionsAboveControls()" not in docks:
        raise SystemExit("reset docks leaves the two docks side by side")
    if "TransitionsAboveControls" not in basic:
        raise SystemExit("stacking would run on every launch")
    body = docks[docks.find("void OBSBasic::StackTransitionsAboveControls()") :]
    if "splitDockWidget(ui->transitionsDock, controlsDock, Qt::Vertical)" not in body:
        raise SystemExit("controls dock is not under scene transitions")

    print("studio identity ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())

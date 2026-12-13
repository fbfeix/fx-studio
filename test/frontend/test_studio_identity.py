#!/usr/bin/env python3
"""FX Studio names itself, drops sponsorship, and stacks the two docks."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def spacer_is_last(ui, layout_name, spacer_name):
    start = ui.find(f'name="{layout_name}"')
    spacer = ui.find(f'name="{spacer_name}"', start)
    if start < 0 or spacer < 0:
        return False
    spacer_end = ui.find("</spacer>", spacer)
    close = ui.find("</layout>", spacer_end)
    between = ui[spacer_end:close]
    return "<widget" not in between and "<layout" not in between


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
    if "#include <OBSApp.hpp>" not in about_cpp:
        raise SystemExit("about box calls QTStr without OBSApp.hpp")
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
    stack = body.split("\nvoid ", 1)[0]
    if "setStretch(" not in stack:
        raise SystemExit("scene transitions stay stretched down the dock")
    if not spacer_is_last(ui, "verticalLayout_8", "verticalSpacer"):
        raise SystemExit("scene transition spacer is not the bottom item")

    controls_ui = read("frontend/forms/OBSBasicControls.ui")
    controls = read("frontend/widgets/OBSBasicControls.cpp")
    if "buttonsVLayout->setStretch(" not in controls:
        raise SystemExit("controls stay stretched down the dock")
    if not spacer_is_last(controls_ui, "buttonsVLayout", "expVSpacer"):
        raise SystemExit("controls spacer is not the bottom item")

    def function(text, name):
        signature = f"void OBSBasic::{name}("
        start = text.find(signature)
        if start < 0:
            raise SystemExit(f"missing {name}")
        nxt = text.find("\nvoid ", start + 1)
        return text[start:] if nxt < 0 else text[start:nxt]

    controls = read("frontend/widgets/OBSBasic_MainControls.cpp")
    product = "https://fx-base.dev/solutions/fx-studio"
    notes = function(controls, "on_actionReleaseNotes_triggered")
    if product not in notes or "obsproject/obs-studio" in notes:
        raise SystemExit("release notes still open OBS Studio")
    website = function(controls, "on_actionWebsite_triggered")
    if product not in website or "obsproject.com" in website:
        raise SystemExit("website still opens OBS Studio")
    portal = function(controls, "on_actionHelpPortal_triggered")
    if "https://fbfeix.github.io/fx-studio/" not in portal or "obsproject.com" in portal:
        raise SystemExit("help portal still opens OBS Studio")
    whats_new = function(controls, "on_actionShowWhatsNew_triggered")
    if product not in whats_new or "WhatsNewInfoThread" in whats_new:
        raise SystemExit("what's new still loads OBS Studio notes")
    discord = function(controls, "on_actionDiscord_triggered")
    if "obsproject.com" in discord:
        raise SystemExit("discord still opens the OBS server")
    if "actionDiscord->setVisible(false)" not in basic:
        raise SystemExit("discord stays in the help menu")

    first_load = function(basic, "OnFirstLoad")
    if "WhatsNewInfoThread" in first_load:
        raise SystemExit("startup still fetches OBS Studio notes")

    if "github.com/obsproject/obs-studio" in about_cpp:
        raise SystemExit("about box still links to OBS Studio")
    if "github.com/fbfeix/fx-studio" not in about_cpp:
        raise SystemExit("about box does not link to this repository")

    transitions = read("frontend/widgets/OBSBasic_Transitions.cpp")
    if "https://obsproject.com/" in transitions or "re-installing OBS Studio" in transitions:
        raise SystemExit("a missing transition still sends people to OBS Studio")
    if product not in transitions:
        raise SystemExit("a missing transition does not point at FX Base")

    print("studio identity ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())

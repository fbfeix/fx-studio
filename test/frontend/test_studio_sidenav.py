#!/usr/bin/env python3
"""The left menu is fixed, collapses to icons, and opens each section."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
NAV = ROOT / "frontend/widgets/StudioSideNav.cpp"
BASIC = ROOT / "frontend/widgets/OBSBasic.cpp"
DOCKS = ROOT / "frontend/widgets/OBSBasic_Docks.cpp"
HEADER = ROOT / "frontend/widgets/OBSBasic.hpp"
CMAKE = ROOT / "frontend/cmake/ui-widgets.cmake"
THEME = ROOT / "frontend/data/themes/Yami.obt"
LIGHT = ROOT / "frontend/data/themes/Yami_Light.ovt"
EN = ROOT / "frontend/data/locale/en-US.ini"
DE = ROOT / "frontend/data/locale/de-DE.ini"

SECTIONS = (
    "scenes",
    "sources",
    "audio",
    "transitions",
    "recordings",
    "streams",
    "virtualcam",
)


def need(path: Path) -> str:
    if not path.exists():
        raise SystemExit(f"missing {path.relative_to(ROOT)}")
    return path.read_text(encoding="utf-8")


def main() -> int:
    nav = need(NAV)
    basic = need(BASIC)
    docks = need(DOCKS)
    header = need(HEADER)
    cmake = need(CMAKE)
    theme = need(THEME)
    light = need(LIGHT)
    en = need(EN)
    de = need(DE)

    if 'setObjectName("studioSideNav")' not in nav and "studioSideNav" not in nav:
        raise SystemExit("the side menu has no studioSideNav name")
    for section in SECTIONS:
        if f'"{section}"' not in nav:
            raise SystemExit(f"the side menu has no {section} entry")
    if "SetCollapsed" not in nav:
        raise SystemExit("the side menu cannot collapse to icons")
    if "navStatus" not in nav or "navCpu" not in nav or "navFps" not in nav:
        raise SystemExit("the side menu has no status at the bottom")
    if 'setObjectName(QStringLiteral("navStatusCard"))' not in nav:
        raise SystemExit("the studio status is not a card")
    if "metricsRow->addWidget(navCpu)" not in nav or "metricsRow->addWidget(navFps)" not in nav:
        raise SystemExit("CPU and FPS are not on one line")
    if "layout->addWidget(navCpu)" in nav or "layout->addWidget(navFps)" in nav:
        raise SystemExit("CPU and FPS are stacked under the status")
    if "navStatusCard->setVisible" not in nav:
        raise SystemExit("the status card stays open when the menu collapses")
    if "Basic.SideNav.Group" not in nav:
        raise SystemExit("the side menu draws the app title instead of the menu")
    if '#include "OBSApp.hpp"' not in nav:
        raise SystemExit("the side menu cannot translate its labels")

    if "studioNavDock" not in basic or "NoDockWidgetFeatures" not in basic:
        raise SystemExit("the side menu is still a movable dock")
    if "setTitleBarWidget" not in basic:
        raise SystemExit("the side menu still has a drag handle")
    if "addDockWidget(Qt::LeftDockWidgetArea, studioNavDock)" not in basic:
        raise SystemExit("the side menu is not fixed on the left")

    if "ShowStudioSection" not in docks or "ShowStudioSection" not in header:
        raise SystemExit("choosing a menu entry does not open its section")
    if "recordingsDock" not in docks.split("ShowStudioSection", 1)[-1]:
        raise SystemExit("recordings are not opened from the left menu")
    for name in ("scenesDock", "sourcesDock", "mixerDock", "transitionsDock", "streamsSectionDock", "virtualCamSectionDock"):
        if name not in docks:
            raise SystemExit(f"the left menu does not open {name}")
    if "ApplyStudioSideNav" not in docks:
        raise SystemExit("a restored layout can move the side menu")

    if "StudioSideNav.cpp" not in cmake:
        raise SystemExit("the side menu is not part of the build")

    for icon in (
        "icon-nav-scenes",
        "icon-nav-sources",
        "icon-nav-audio",
        "icon-nav-transitions",
        "icon-nav-recordings",
        "icon-nav-streams",
        "icon-nav-virtualcam",
    ):
        if f".{icon}" not in theme or f".{icon}" not in light:
            raise SystemExit(f"missing theme icon {icon}")
    if "#studioSideNav QToolButton:checked" not in theme:
        raise SystemExit("the selected menu entry is not marked")
    checked = theme.split("#studioSideNav QToolButton:checked", 1)[-1][:240]
    light_checked = light.split("#studioSideNav QToolButton:checked", 1)[-1][:240]
    if "#284CB8" not in checked or "#D6E2FA" not in light_checked:
        raise SystemExit("the selected entry is not the theme blue")
    if "#3B2F8A" in theme or "#D9D6F5" in light:
        raise SystemExit("the selected entry is still purple")
    if "#navStatusCard" not in theme or "#navStatusCard" not in light:
        raise SystemExit("the status card has no frame")

    for key in (
        "Basic.SideNav.Group",
        "Basic.SideNav.Audio",
        "Basic.SideNav.Streams",
        "Basic.SideNav.Collapse",
        "Basic.SideNav.Ready",
    ):
        if f"{key}=" not in en or f"{key}=" not in de:
            raise SystemExit(f"missing locale {key}")

    print("studio side nav ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())

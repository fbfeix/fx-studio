#!/usr/bin/env python3
"""The Linux updater stays on the fork release and keeps the Help menu."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def main():
    basic = read("frontend/widgets/OBSBasic.cpp")
    if "#if !defined(__linux__)" not in basic or "delete ui->actionCheckForUpdates;" not in basic:
        raise SystemExit("linux still removes Check For Updates")
    if "defined(_WIN32) || defined(__APPLE__) || defined(__linux__)" not in basic:
        raise SystemExit("a disabled updater does not disable the linux menu")

    updater = read("frontend/widgets/OBSBasic_Updater.cpp")
    if "60 * 60 * 24 * 4" not in updater:
        raise SystemExit("windows update interval changed")
    if "60LL * 60 * 24" not in updater or "RunLinuxUpdateCheck" not in updater:
        raise SystemExit("linux update check is not daily")

    check = read("frontend/utility/LinuxUpdateCheck.cpp")
    for token in (
        "kLinuxUpdateManifestUrl",
        "LinuxUpdateInstallArgv",
        "64 * 1024",
        "512LL * 1024 * 1024",
        "NoLessSafeRedirectPolicy",
        "Update.Available.Text",
        "Update.Install",
        "Update.Later",
    ):
        if token not in check:
            raise SystemExit(f"update check missing {token}")
    if "obsproject.com" in check:
        raise SystemExit("linux updater points at official OBS")

    version = read("cmake/common/versionconfig.cmake")
    if "NOT DEFINED OBS_COMMIT" not in version or "git rev-parse HEAD" not in version:
        raise SystemExit("running commit is not embedded")

    linux = read("frontend/cmake/os-linux.cmake")
    if "utility/LinuxUpdate.cpp" not in linux or "utility/LinuxUpdateCheck.cpp" not in linux:
        raise SystemExit("linux updater is not built")
    if 'OBS_COMMIT="${OBS_COMMIT}"' not in linux:
        raise SystemExit("linux updater has no commit")

    workflow = read(".github/workflows/push.yaml")
    if "test/update" not in workflow or "test/github/test-publish-installers.sh" not in workflow:
        raise SystemExit("update checks are not on master")

    keys = [
        "Update.Available.Title",
        "Update.Available.Text",
        "Update.Install",
        "Update.Later",
        "Update.Current.Text",
        "Update.Failed.Text",
        "Update.InstallFailed.Text",
        "Update.Restart.Text",
        "Update.Downloading",
    ]
    for locale in ("frontend/data/locale/en-US.ini", "frontend/data/locale/de-DE.ini"):
        text = read(locale)
        for key in keys:
            if f"{key}=" not in text:
                raise SystemExit(f"{locale} missing {key}")

    print("linux update wiring ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())

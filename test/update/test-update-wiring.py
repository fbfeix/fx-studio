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
        "kLinuxUpdateLatestUrl",
        "LinuxUpdateTagFromLatestRelease",
        "LinuxUpdateManifestUrl",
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
    if "obsproject.com" in check or "download/installer" in check:
        raise SystemExit("linux updater points at official OBS or the installer tag")

    header = read("frontend/utility/LinuxUpdate.hpp")
    if "api.github.com/repos/fbfeix/fx-studio/releases/latest" not in header:
        raise SystemExit("latest release url missing")
    if "download/installer" in header:
        raise SystemExit("header still pins the installer tag")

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
    if "test/github/test-macos-tag-build.py" not in workflow:
        raise SystemExit("macos tag check is not on master")
    if "test/frontend/test_status_version.py" not in workflow:
        raise SystemExit("status version check is not on master")
    if "test/frontend/test_studio_identity.py" not in workflow:
        raise SystemExit("studio identity check is not on master")
    if "test/frontend/test_recordings_dock.py" not in workflow:
        raise SystemExit("recording preview check is not on master")
    if "test/frontend/test_cloud_sync.py" not in workflow:
        raise SystemExit("cloud sync check is not on master")
    if "test/frontend/test_prompt_copies.py" not in workflow:
        raise SystemExit("prompt copy check is not on master")
    if "test/frontend/test_prompt_copy.cpp" not in workflow:
        raise SystemExit("prompt copy unit test is not on master")
    if "test/theme/test_dock_contrast.py" not in workflow:
        raise SystemExit("dock icon check is not on master")
    if "test/cmake/test-versionconfig.sh" not in workflow:
        raise SystemExit("version tag check is not on master")
    if "test/cmake/test-version-tag-define.sh" not in workflow:
        raise SystemExit("version tag define check is not on master")
    publish = workflow.split("  publish-installers:\n", 1)[1].split("\n  compatibility-validation:", 1)[0]
    if "refs/heads/master" in publish:
        raise SystemExit("publish installers still runs on master")
    if "github.ref_type == 'tag'" not in publish:
        raise SystemExit("publish installers is not limited to a tag")

    script = read(".github/scripts/publish-installers.sh")
    for forbidden in ("local tag=installer", "--cleanup-tag", "--prerelease"):
        if forbidden in script:
            raise SystemExit(f"publish still replaces the installer prerelease ({forbidden})")
    if "FX_RELEASE_TAG" not in script and "GITHUB_REF_NAME" not in script:
        raise SystemExit("publish has no version tag")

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

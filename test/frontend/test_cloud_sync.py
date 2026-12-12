#!/usr/bin/env python3
"""Finished recordings can sync to S3-compatible storage, off by default."""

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


def function_body(source, signature):
    start = source.find(signature)
    if start < 0:
        raise SystemExit(f"missing {signature}")
    rest = source[start:]
    brace = rest.find("{")
    if brace < 0:
        raise SystemExit(f"missing body for {signature}")
    depth = 0
    for index, char in enumerate(rest[brace:], brace):
        if char == "{":
            depth += 1
        elif char == "}":
            depth -= 1
            if depth == 0:
                return rest[: index + 1]
    raise SystemExit(f"unclosed {signature}")


def main():
    dialog = read("frontend/dialogs/CloudSyncPage.cpp")
    for token in (
        "cloudSyncEnabled",
        "cloudEndpoint",
        "cloudRegion",
        "cloudBucket",
        "cloudAccessKey",
        "cloudSecret",
        "cloudPrefix",
        "cloudPathStyle",
        "cloudRetention",
        "https://fsn1.your-objectstorage.com",
        "fsn1",
        "QLineEdit::Password",
        '"CloudSync"',
        "Basic.CloudSync.KeepLocal",
        "Basic.CloudSync.PreviewOnly",
    ):
        if token not in dialog:
            raise SystemExit(f"cloud dialog is missing {token}")
    if "setChecked(true)" in dialog.split("cloudSyncEnabled", 1)[0]:
        raise SystemExit("sync checkbox is forced on")

    app = read("frontend/OBSApp.cpp")
    if 'config_set_default_bool(userConfig, "CloudSync", "Enabled", false)' not in app:
        raise SystemExit("sync does not default off")

    header = read("frontend/utility/cloud/fx_cloud.h")
    if 'extern "C"' not in header:
        raise SystemExit("fx_cloud.h has no extern \"C\"")
    for token in ("fx_cloud_put_file", "fx_cloud_get_file", "fx_cloud_open", "fx_cloud_open_memory"):
        if token not in header:
            raise SystemExit(f"fx_cloud.h is missing {token}")

    recording = read("frontend/widgets/OBSBasic_Recording.cpp")
    for signature in ("void OBSBasic::RecordingStop", "void OBSBasic::VerticalRecordingStop"):
        body = function_body(recording, signature)
        if "code == OBS_OUTPUT_SUCCESS" not in body:
            raise SystemExit(f"{signature} does not check a successful stop")
        branch = body.split("code == OBS_OUTPUT_SUCCESS", 1)[1]
        if "EnqueueCloudUpload" not in branch:
            raise SystemExit(f"{signature} does not upload after success")

    uploader = read("frontend/utility/cloud/CloudUploader.cpp")
    if "cloud-recordings.json" not in uploader or "obs-studio" not in uploader:
        raise SystemExit("cloud index is not stored beside the user config")
    for path in (
        "frontend/utility/cloud/CloudUploader.cpp",
        "frontend/utility/cloud/CloudStore.cpp",
        "frontend/widgets/OBSBasic_Recording.cpp",
        "frontend/docks/RecordingsDock.cpp",
        "frontend/dialogs/CloudSyncPage.cpp",
    ):
        for line in read(path).splitlines():
            if "cloud-recordings.json" in line and "Videos" in line:
                raise SystemExit(f"{path} puts the index under Videos")

    settings_header = read("frontend/settings/OBSBasicSettings.hpp")
    pages = settings_header.split("enum Pages", 1)[1].split("}", 1)[0]
    if "CLOUD" not in pages:
        raise SystemExit("settings window has no cloud page")
    settings = read("frontend/settings/OBSBasicSettings.cpp")
    for token in ("CloudSyncPage", "ShowCloudPage", "cloudChanged"):
        if token not in settings:
            raise SystemExit(f"settings window is missing {token}")
    basic = read("frontend/widgets/OBSBasic.cpp")
    if "OpenSettingsWindow(true)" not in basic:
        raise SystemExit("recordings dock does not open the settings page")
    if "CloudSyncDialog" in basic:
        raise SystemExit("cloud settings still use a separate dialog")

    dock = read("frontend/docks/RecordingsDock.cpp")
    for token in (
        "Basic.CloudSync.Open",
        "Basic.Recordings.Download",
        "Basic.Recordings.StatusLocal",
        "Basic.Recordings.StatusUploading",
        "Basic.Recordings.StatusCloud",
        "RenameRecordingTake",
        "ffmpeg",
        "setPixmap",
    ):
        if token not in dock:
            raise SystemExit(f"recordings dock is missing {token}")

    for locale in ("frontend/data/locale/en-US.ini", "frontend/data/locale/de-DE.ini"):
        for key in (
            "Basic.Settings.Cloud",
            "Basic.CloudSync.Title",
            "Basic.CloudSync.Open",
            "Basic.CloudSync.Enabled",
            "Basic.CloudSync.Endpoint",
            "Basic.CloudSync.Region",
            "Basic.CloudSync.Bucket",
            "Basic.CloudSync.AccessKey",
            "Basic.CloudSync.Secret",
            "Basic.CloudSync.Prefix",
            "Basic.CloudSync.PathStyle",
            "Basic.CloudSync.Retention",
            "Basic.CloudSync.KeepLocal",
            "Basic.CloudSync.PreviewOnly",
            "Basic.Recordings.StatusLocal",
            "Basic.Recordings.StatusUploading",
            "Basic.Recordings.StatusCloud",
            "Basic.Recordings.Download",
        ):
            require_key(locale, key)

    workflow = read(".github/workflows/push.yaml")
    if "test/frontend/test_cloud_sync.py" not in workflow:
        raise SystemExit("cloud sync check is not on master")

    print("cloud sync ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())

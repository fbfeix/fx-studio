#!/usr/bin/env python3
"""Recording rows can copy a configured prompt and delete the local take."""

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
    header = read("frontend/settings/OBSBasicSettings.hpp")
    pages = header.split("enum Pages", 1)[1].split("NUM_PAGES", 1)[0]
    if "PROMPTS" not in pages:
        raise SystemExit("settings have no prompts page")
    if "ShowPromptsPage" not in header or "promptsChanged" not in header:
        raise SystemExit("the prompts page is not saved with the other settings")

    page = read("frontend/dialogs/PromptCopiesPage.cpp")
    for token in ("promptCopiesList", "promptCopyName", "promptCopyBody", "promptCopyAdd", "promptCopyRemove"):
        if token not in page:
            raise SystemExit(f"prompts page is missing {token}")
    if "PromptCopies" not in page or "Document" not in page:
        raise SystemExit("prompts are not stored in the user config")

    dock = read("frontend/docks/RecordingsDock.cpp")
    if "DeleteRecordingFiles" not in dock or "QMessageBox::Cancel" not in dock:
        raise SystemExit("deleting a recording does not ask first")
    if "setDefaultButton(QMessageBox::Cancel)" not in dock:
        raise SystemExit("delete confirms with cancel as the default")
    if "QMenu" not in dock or "Render(" not in dock:
        raise SystemExit("a recording has no prompt menu")
    if "OpenPromptSettings" not in read("frontend/widgets/OBSBasic.cpp"):
        raise SystemExit("the recordings dock cannot open the prompts page")

    app = read("frontend/OBSApp.cpp")
    if 'config_set_default_string(userConfig, "PromptCopies", "Document", "")' not in app:
        raise SystemExit("prompt copies are not empty until configured")

    for locale in ("frontend/data/locale/en-US.ini", "frontend/data/locale/de-DE.ini"):
        for key in (
            "Basic.Settings.Prompts",
            "Basic.PromptCopies.Intro",
            "Basic.PromptCopies.New",
            "Basic.PromptCopies.Add",
            "Basic.PromptCopies.Remove",
            "Basic.PromptCopies.Name",
            "Basic.PromptCopies.Body",
            "Basic.Recordings.Copy",
            "Basic.Recordings.CopySetup",
            "Basic.Recordings.Delete",
            "Basic.Recordings.DeleteTitle",
            "Basic.Recordings.DeletePrompt",
            "Basic.Recordings.DeleteFailed",
            "Basic.Recordings.DeleteBusy",
        ):
            require_key(locale, key)
        intro = ""
        for line in read(locale).splitlines():
            if line.startswith("Basic.PromptCopies.Intro="):
                intro = line
        for token in ("{name}", "{path}", "{filename}", "{dir}", "{vertical}", "{audio}"):
            if token not in intro:
                raise SystemExit(f"{locale} does not mention {token}")

    workflow = read(".github/workflows/push.yaml")
    if "test/frontend/test_prompt_copies.py" not in workflow:
        raise SystemExit("prompt copy check is not on master")
    if "test/frontend/test_prompt_copy.cpp" not in workflow:
        raise SystemExit("prompt copy unit test is not on master")

    print("prompt copies ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())

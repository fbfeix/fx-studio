#!/usr/bin/env python3
"""The FX Studio handbook builds as a local static site and names no secret."""

import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    file = ROOT / path
    if not file.is_file():
        raise SystemExit(f"missing {path}")
    return file.read_text(encoding="utf-8")


def yaml_block(text, key):
    lines = text.splitlines()
    grabbed = []
    active = False
    prefix = f"  {key}:"
    for line in lines:
        if line.startswith(prefix):
            active = True
            rest = line.split(":", 1)[1].strip()
            if rest and rest not in {"|", ">", "|-", ">-"}:
                grabbed.append(rest.strip("'\""))
            continue
        if not active:
            continue
        if line.startswith("  ") and not line.startswith("   "):
            break
        if line and not line.startswith(" "):
            break
        grabbed.append(line.strip())
    if not grabbed:
        raise SystemExit(f"fx-deploy.yaml has no {key}")
    return "\n".join(grabbed)


def main():
    builder = ROOT / "docs/handbuch/build.py"
    if not builder.is_file():
        raise SystemExit("handbook builder is missing")

    with tempfile.TemporaryDirectory(prefix="fx-handbuch-") as raw:
        out = Path(raw)
        built = subprocess.run(
            [sys.executable, str(builder), "--out", str(out)],
            cwd=ROOT,
            check=False,
            text=True,
            capture_output=True,
        )
        if built.returncode != 0:
            raise SystemExit(built.stderr or built.stdout or "handbook build failed")

        pages = {
            "index.html": ["Hochformat", "GNU General Public License"],
            "installieren.html": ["Nicht jetzt", "1:0.0.1", "Ubuntu 24.04"],
            "aufnahmen.html": ["{filename}", "Abbrechen"],
            "cloud.html": ["S3", "Google Drive und OneDrive sind nicht dabei."],
            "updates.html": ["obsproject.com", "Nach Updates suchen"],
        }
        for name, needles in pages.items():
            page = out / name
            if not page.is_file():
                raise SystemExit(f"handbook has no {name}")
            html = page.read_text(encoding="utf-8")
            for needle in needles:
                if needle not in html:
                    raise SystemExit(f"{name} does not mention {needle}")
            if "<script" in html.lower():
                raise SystemExit(f"{name} loads a script")
            if 'rel="stylesheet" href="site.css"' not in html:
                raise SystemExit(f"{name} does not use the local stylesheet")
            for remote in (
                "fonts.googleapis",
                "fonts.gstatic",
                "cdn.jsdelivr",
                "unpkg.com",
                "cdnjs.cloudflare",
            ):
                if remote in html:
                    raise SystemExit(f"{name} loads {remote}")

        css = (out / "site.css").read_text(encoding="utf-8")
        if "fonts.googleapis" in css or "url(http" in css:
            raise SystemExit("stylesheet loads a remote asset")
        if "GenBkBasR.ttf" not in css:
            raise SystemExit("stylesheet does not name the local font")
        if not (out / "fonts/GenBkBasR.ttf").is_file():
            raise SystemExit("built site has no font file")
        if not (out / "fonts/OFL.txt").is_file():
            raise SystemExit("built site has no font license")

    manifest = read("fx-deploy.yaml")
    for needle in (
        "slug: fx-studio",
        "type: other",
        "repoLink: https://github.com/fbfeix/fx-studio",
        "documentationLink: https://fbfeix.github.io/fx-studio/",
        "isPublic: true",
        "platform: Ubuntu",
        'version: "24.04"',
        "file: COPYING",
        "frontend/cmake/linux/icons/obs-logo-512.png",
        "- icon",
    ):
        if needle not in manifest:
            raise SystemExit(f"catalogue manifest misses {needle}")
    if "\n  prices:" in manifest or manifest.startswith("prices:"):
        raise SystemExit("catalogue manifest sets a price")
    for key in ("shortDescription", "longDescription", "changelog"):
        block = yaml_block(manifest, key)
        if "http://" in block or "https://" in block:
            raise SystemExit(f"{key} contains a link")
        if "feat:" in block or "fix:" in block:
            raise SystemExit(f"{key} reads like a commit subject")
    if "Google Drive und OneDrive sind nicht dabei." not in yaml_block(
        manifest, "longDescription"
    ):
        raise SystemExit("catalogue text promises a cloud drive")

    pages_workflow = read(".github/workflows/pages.yaml")
    if "secrets." in pages_workflow:
        raise SystemExit("handbook workflow asks for a secret")
    if "pages: write" not in pages_workflow or "id-token: write" not in pages_workflow:
        raise SystemExit("handbook workflow cannot publish pages")
    if "pull_request_target" in pages_workflow:
        raise SystemExit("handbook workflow runs untrusted pull request code with permission")
    if "actions/deploy-pages@" not in pages_workflow:
        raise SystemExit("handbook workflow does not deploy pages")

    push = read(".github/workflows/push.yaml")
    if "'docs/handbuch/**'" not in push:
        raise SystemExit("app pipeline still rebuilds for a handbook edit")

    print("handbook ok")


if __name__ == "__main__":
    main()

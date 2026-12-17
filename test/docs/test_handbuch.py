#!/usr/bin/env python3
"""The FX Studio handbook builds as a local static site and names no secret."""

import json
import os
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
            "index.html": [
                'lang="en"',
                'class="brand"',
                "icon.png",
                "FX Studio",
                "vertical",
                "GNU General Public License",
                "images/window.png",
                "download.html",
                'hreflang="de"',
            ],
            "install.html": [
                "Not now",
                "1:0.0.1",
                "Ubuntu 24.04",
                "v0.0.5",
                "curl -fL -o /tmp/OBS-Studio-Ubuntu-24.04-x86_64.deb",
                "sudo apt install --reinstall /tmp/OBS-Studio-Ubuntu-24.04-x86_64.deb",
                "Do not install the Ubuntu 26.04 package on Ubuntu 24.04.",
            ],
            "recordings.html": ["{filename}", "Cancel", "images/recording-row.png"],
            "cloud.html": [
                "S3",
                "Google Drive and OneDrive are not included.",
                "images/cloud-settings.png",
            ],
            "updates.html": [
                "obsproject.com",
                "Check for updates",
                "https://fx-base.dev/solutions/fx-studio",
                "v0.0.5",
            ],
            "download.html": [
                "OBS-Studio-Ubuntu-24.04-x86_64.deb",
                "https://fx-base.dev/solutions/fx-studio",
                "OBS-Studio-Ubuntu-26.04-x86_64.deb",
            ],
            "de/index.html": [
                'lang="de"',
                'class="brand"',
                "Hochformat",
                "GNU General Public License",
                "../images/window.png",
                'hreflang="en"',
            ],
            "de/installieren.html": [
                "Nicht jetzt",
                "1:0.0.1",
                "v0.0.5",
                "curl -fL -o /tmp/OBS-Studio-Ubuntu-24.04-x86_64.deb",
                "sudo apt install --reinstall /tmp/OBS-Studio-Ubuntu-24.04-x86_64.deb",
                "Die Datei für Ubuntu 26.04 nicht auf Ubuntu 24.04 installieren.",
            ],
            "de/aufnahmen.html": ["{filename}", "Abbrechen"],
            "de/updates.html": [
                "Nach Updates suchen",
                "obsproject.com",
                "https://fx-base.dev/solutions/fx-studio",
                "v0.0.5",
            ],
            "de/herunterladen.html": [
                "OBS-Studio-Ubuntu-24.04-x86_64.deb",
                "https://fx-base.dev/solutions/fx-studio",
            ],
            "installieren.html": ["de/installieren.html"],
            "aufnahmen.html": ["de/aufnahmen.html"],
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
            stylesheet = 'href="../site.css"' if name.startswith("de/") else 'href="site.css"'
            if name in {"installieren.html", "aufnahmen.html"}:
                stylesheet = None
            if stylesheet and stylesheet not in html:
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
            if 'class="brand"' in html:
                if html.find('class="brand"') > html.find('class="links"'):
                    raise SystemExit(f"{name} puts the name under the menu")

        for image in (
            "images/controls.png",
            "images/cloud-settings.png",
            "images/recording-row.png",
        ):
            if not (out / image).is_file():
                raise SystemExit(f"built site has no {image}")

        css = (out / "site.css").read_text(encoding="utf-8")
        if "fonts.googleapis" in css or "url(http" in css:
            raise SystemExit("stylesheet loads a remote asset")
        if "GenBkBasR.ttf" not in css:
            raise SystemExit("stylesheet does not name the local font")
        if css.count("position: sticky") < 2:
            raise SystemExit("the name does not stay visible while scrolling")
        if ".brand" not in css:
            raise SystemExit("stylesheet has no brand")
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
        'version: "26.04"',
        "platform: macOS",
        "file: COPYING",
        "frontend/cmake/linux/icons/obs-logo-512.png",
        "- icon",
        "docs/handbuch/images/window.png",
        "- cover",
        "YouTube",
        "Instagram",
        "TikTok",
    ):
        if needle not in manifest:
            raise SystemExit(f"catalogue manifest misses {needle}")
    if "Windows" in yaml_block(manifest, "compatibilities"):
        raise SystemExit("catalogue lists Windows, which this fork does not build")
    window = ROOT / "docs/handbuch/images/window.png"
    if not window.is_file():
        raise SystemExit("catalogue cover is not a window image")
    header = window.read_bytes()[16:24]
    width, height = int.from_bytes(header[:4], "big"), int.from_bytes(header[4:], "big")
    if width < 1200 or height < 800:
        raise SystemExit(f"catalogue cover is a crop ({width}x{height})")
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
    if "unscharf" in yaml_block(manifest, "screenshots"):
        raise SystemExit("catalogue cover still describes a blurred desktop")
    if "Versionshinweise" not in yaml_block(manifest, "changelog"):
        raise SystemExit("catalogue changelog still describes the previous page")
    if "Kopieren ein Symbol" not in yaml_block(manifest, "changelog"):
        raise SystemExit("catalogue changelog does not describe the recording icons")
    german = read("docs/handbuch/pages/de/start.html")
    english = read("docs/handbuch/pages/en/start.html")
    if "festes Bild" not in german or "unscharf" in german:
        raise SystemExit("German start page still describes a blurred desktop")
    if "still image" not in english or "blurred" in english:
        raise SystemExit("English start page still describes a blurred desktop")

    pages_workflow = read(".github/workflows/pages.yaml")
    if "secrets." in pages_workflow:
        raise SystemExit("handbook workflow asks for a secret")
    catalogue = read(".github/workflows/catalogue.yaml")
    if "secrets.FX_API_KEY" not in catalogue:
        raise SystemExit("catalogue workflow does not use the repository secret")
    if "secrets.FXBASE_CLIENT_ID" not in catalogue or "secrets.FXBASE_CLIENT_SECRET" not in catalogue:
        raise SystemExit("catalogue workflow does not use the OAuth client")
    if "--tag 0.0.7" not in catalogue:
        raise SystemExit("catalogue workflow does not publish 0.0.7")
    if "0.0.4-page" in catalogue or "--tag 0.0.5" in catalogue or "--tag 0.0.6" in catalogue:
        raise SystemExit("catalogue workflow republishes a version that already exists")
    if "releases/latest/download" in catalogue:
        raise SystemExit("catalogue workflow follows a moving download")
    if "releases/download/v0.0.7/OBS-Studio-Ubuntu-24.04-x86_64.deb" not in catalogue:
        raise SystemExit("catalogue workflow does not point at the v0.0.7 package")
    if "DELETE" in catalogue or "--replace" in catalogue:
        raise SystemExit("catalogue workflow deletes a published version")
    if "echo" in catalogue.lower():
        raise SystemExit("catalogue workflow prints its environment")
    if "pull_request" in catalogue:
        raise SystemExit("catalogue workflow runs for a pull request")
    publisher = read("docs/handbuch/publish_catalogue.py")
    if "x-api-key" not in publisher:
        raise SystemExit("catalogue publisher does not send the key as a header")
    if "oauth/token" not in publisher or "client_credentials" not in publisher:
        raise SystemExit("catalogue publisher does not request an OAuth token")
    if "User-Agent" not in publisher:
        raise SystemExit("catalogue publisher uses the blocked Python client signature")
    sys.path.insert(0, str(ROOT / "docs/handbuch"))
    import publish_catalogue

    if publish_catalogue.normalize_key("  ab \n") != "ab":
        raise SystemExit("catalogue publisher keeps whitespace on the key")
    if publish_catalogue.normalize_key('"ab"') != "ab":
        raise SystemExit("catalogue publisher keeps quotes on the key")
    if publish_catalogue.normalize_key("FX_API_KEY=ab") != "ab":
        raise SystemExit("catalogue publisher keeps an assignment on the key")
    if publish_catalogue.auth_mode({
        "FXBASE_CLIENT_ID": "gitlab-ci-bot",
        "FXBASE_CLIENT_SECRET": "x" * 20,
        "FX_API_KEY": "a" * 64,
    }) != "oauth":
        raise SystemExit("catalogue publisher prefers the legacy key over the OAuth client")
    if publish_catalogue.auth_mode({"FX_API_KEY": "a" * 64}) != "api-key":
        raise SystemExit("catalogue publisher drops the legacy key")
    token_body = publish_catalogue.token_request("gitlab-ci-bot", "secret-value")
    if token_body.get("grant_type") != "client_credentials":
        raise SystemExit("catalogue token request is not client_credentials")
    if token_body.get("scope") != "products:write products:publish":
        raise SystemExit("catalogue token request omits the publish scope")
    if token_body.get("client_id") != "gitlab-ci-bot":
        raise SystemExit("catalogue token request drops the client id")
    if "DELETE" in publisher:
        raise SystemExit("catalogue publisher deletes a published version")

    described = publish_catalogue.describe(ROOT / "fx-deploy.yaml", ROOT)
    roles = {role for shot in described["screenshots"] for role in shot["roles"]}
    if roles != {"icon", "cover"}:
        raise SystemExit(f"catalogue screenshots have roles {roles}")
    body = publish_catalogue.payload(
        described,
        version="0.0.4",
        file_download_url="https://github.com/fbfeix/fx-studio/releases/latest/download/OBS-Studio-Ubuntu-24.04-x86_64.deb",
    )
    if body.get("prices"):
        raise SystemExit("catalogue payload sets a price")
    if body.get("version") != "0.0.4":
        raise SystemExit("catalogue payload version is not 0.0.4")
    if "GNU" not in body["agreements"][0]["text"]:
        raise SystemExit("catalogue payload drops the license")
    dry = subprocess.run(
        [sys.executable, str(ROOT / "docs/handbuch/publish_catalogue.py"), "--dry-run"],
        cwd=ROOT,
        check=False,
        text=True,
        capture_output=True,
        env={**dict(**{k: v for k, v in __import__("os").environ.items()}), "FX_API_KEY": "do-not-print-this-key"},
    )
    if dry.returncode != 0:
        raise SystemExit(dry.stderr or "catalogue dry run failed")
    if "do-not-print-this-key" in dry.stdout or "do-not-print-this-key" in dry.stderr:
        raise SystemExit("catalogue dry run prints the API key")
    import studio_shot

    try:
        studio_shot.validate_collection(
            {"sources": [{"id": "monitor_capture", "name": "Screen", "settings": {}}]},
            Path("/tmp/fx-studio-shot-test"),
        )
    except studio_shot.UnsafeShot:
        pass
    else:
        raise SystemExit("studio shot accepts a screen capture")

    outside = {
        "sources": [
            {
                "id": "image_source",
                "name": "Logo",
                "settings": {"file": "/home/felix/still.png"},
            }
        ]
    }
    try:
        studio_shot.validate_collection(outside, Path("/tmp/fx-studio-shot-test"))
    except studio_shot.UnsafeShot:
        pass
    else:
        raise SystemExit("studio shot accepts a picture from a home directory")

    with tempfile.TemporaryDirectory(prefix="fx-studio-shot-", dir="/tmp") as raw_home:
        home = Path(raw_home)
        logo = ROOT / "frontend/cmake/linux/icons/obs-logo-512.png"
        studio_shot.write_home(home, logo)
        scene_file = home / ".config/obs-studio/basic/scenes/Studio.json"
        collection = json.loads(scene_file.read_text(encoding="utf-8"))
        studio_shot.validate_collection(collection, home)
        user_ini = (home / ".config/obs-studio/user.ini").read_text(encoding="utf-8")
        if "FirstRun=true" not in user_ini:
            raise SystemExit("studio shot still runs the first-start wizard")
        basic = (home / ".config/obs-studio/basic/profiles/Studio/basic.ini").read_text(
            encoding="utf-8"
        )
        if "FilePath=Studio" not in basic:
            raise SystemExit("studio shot records into a personal directory")
        if "/home/" in user_ini or "/home/" in basic:
            raise SystemExit("studio shot config names a home directory")

    command = studio_shot.studio_command(Path("/usr/local/bin/fx-studio"))
    for flag in (
        "--multi",
        "--disable-updater",
        "--disable-missing-files-check",
        "--collection",
        "Studio",
        "--scene",
        "Bild",
    ):
        if flag not in command:
            raise SystemExit(f"studio shot command misses {flag}")
    if "--portable" in command or "--startrecording" in command or "--startstreaming" in command:
        raise SystemExit("studio shot records, streams, or uses portable mode")

    saved_display = os.environ.get("DISPLAY")
    os.environ["DISPLAY"] = ":1"
    try:
        try:
            studio_shot.isolated_environment(Path("/tmp/fx-studio-shot-env"), ":1")
        except studio_shot.UnsafeShot:
            pass
        else:
            raise SystemExit("studio shot attaches to the current display")
        try:
            studio_shot.isolated_environment(Path("/tmp/fx-studio-shot-env"), ":0")
        except studio_shot.UnsafeShot:
            pass
        else:
            raise SystemExit("studio shot attaches to a desktop display")
        env = studio_shot.isolated_environment(Path("/tmp/fx-studio-shot-env"), ":97")
    finally:
        if saved_display is None:
            os.environ.pop("DISPLAY", None)
        else:
            os.environ["DISPLAY"] = saved_display
    if env["HOME"] != "/tmp/fx-studio-shot-env":
        raise SystemExit("studio shot keeps the real home")
    if env["DISPLAY"] != ":97":
        raise SystemExit("studio shot display is not the virtual one")
    if env["XDG_CONFIG_HOME"] != "/tmp/fx-studio-shot-env/.config":
        raise SystemExit("studio shot does not isolate the config directory")
    if "/home/" in env["XDG_CONFIG_HOME"] or "/home/" in env["HOME"]:
        raise SystemExit("studio shot environment names a home directory")

    source = (ROOT / "docs/handbuch/studio_shot.py").read_text(encoding="utf-8")
    if "expanduser" in source or "~/.config" in source:
        raise SystemExit("studio shot reads the home config")

    if "studio_shot.py" not in pages_workflow:
        raise SystemExit("handbook workflow does not capture the studio window")
    if "inputs.capture" not in pages_workflow:
        raise SystemExit("handbook workflow captures on every publish")

    if "pages: write" not in pages_workflow or "id-token: write" not in pages_workflow:
        raise SystemExit("handbook workflow cannot publish pages")
    if "pull_request_target" in pages_workflow:
        raise SystemExit("handbook workflow runs untrusted pull request code with permission")
    if "actions/deploy-pages@" not in pages_workflow:
        raise SystemExit("handbook workflow does not deploy pages")

    push = read(".github/workflows/push.yaml")
    if "'docs/handbuch/**'" not in push:
        raise SystemExit("app pipeline still rebuilds for a handbook edit")
    if ".github/workflows/catalogue.yaml" not in push:
        raise SystemExit("app pipeline rebuilds for a catalogue publish")

    print("handbook ok")


if __name__ == "__main__":
    main()

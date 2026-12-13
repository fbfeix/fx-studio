#!/usr/bin/env python3
"""Write the FX Studio handbook as a directory of static files."""

import argparse
import shutil
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]

ENGLISH = [
    ("index.html", "Overview", "FX Studio", "start.html", "de/index.html"),
    ("install.html", "Install", "Install", "install.html", "de/installieren.html"),
    ("recordings.html", "Recordings", "Recordings", "recordings.html", "de/aufnahmen.html"),
    ("cloud.html", "Cloud", "Cloud", "cloud.html", "de/cloud.html"),
    ("updates.html", "Updates", "Updates", "updates.html", "de/updates.html"),
    ("download.html", "Download", "Download", "download.html", "de/herunterladen.html"),
]

GERMAN = [
    ("index.html", "Überblick", "FX Studio", "start.html", "../index.html"),
    ("installieren.html", "Installieren", "Installieren", "installieren.html", "../install.html"),
    ("aufnahmen.html", "Aufnahmen", "Aufnahmen", "aufnahmen.html", "../recordings.html"),
    ("cloud.html", "Cloud", "Cloud", "cloud.html", "../cloud.html"),
    ("updates.html", "Updates", "Updates", "updates.html", "../updates.html"),
    ("herunterladen.html", "Herunterladen", "Herunterladen", "herunterladen.html", "../download.html"),
]

REDIRECTS = {
    "installieren.html": "de/installieren.html",
    "aufnahmen.html": "de/aufnahmen.html",
}


def render(current, heading, body, pages, assets, language, other_label, other_href):
    links = []
    for filename, label, _heading, _source, _other in pages:
        mark = ' aria-current="page"' if filename == current else ""
        links.append(
            f'<a href="{filename}"{mark}>'
            f'<span class="lamp" aria-hidden="true"></span>{label}</a>'
        )
    document_title = "FX Studio" if current == "index.html" else f"{heading} · FX Studio"
    home = "index.html"
    return f"""<!DOCTYPE html>
<html lang="{language}">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{document_title}</title>
<link rel="stylesheet" href="{assets}site.css">
<link rel="icon" href="{assets}icon.png">
</head>
<body>
<a class="skip" href="#text">{'Zum Text' if language == 'de' else 'Skip to the text'}</a>
<div class="frame">
<nav>
<a class="brand" href="{home}"><img src="{assets}icon.png" width="512" height="512" alt=""><span>FX Studio</span></a>
<div class="links">
{chr(10).join(links)}
</div>
<p class="lang"><a href="{other_href}" hreflang="{'en' if language == 'de' else 'de'}" lang="{'en' if language == 'de' else 'de'}">{other_label}</a></p>
</nav>
<main id="text">
<h1>{heading}</h1>
{body}
<p class="source"><a href="https://github.com/fbfeix/fx-studio">{'Quelle im Repository' if language == 'de' else 'Source in the repository'}</a></p>
</main>
</div>
</body>
</html>
"""


def redirect(target, title):
    return f"""<!DOCTYPE html>
<html lang="de">
<head>
<meta charset="utf-8">
<meta http-equiv="refresh" content="0; url={target}">
<link rel="canonical" href="{target}">
<title>{title}</title>
</head>
<body>
<p><a href="{target}">{title}</a></p>
</body>
</html>
"""


def write_language(out, subdir, pages, source_dir, assets, language, other_label):
    destination = out / subdir
    destination.mkdir(parents=True, exist_ok=True)
    for filename, _label, heading, source, other in pages:
        body = (HERE / "pages" / source_dir / source).read_text(encoding="utf-8").strip()
        html = render(filename, heading, body, pages, assets, language, other_label, other)
        (destination / filename).write_text(html, encoding="utf-8")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", required=True)
    args = parser.parse_args()
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    shutil.copy(HERE / "site.css", out / "site.css")
    fonts = out / "fonts"
    fonts.mkdir(exist_ok=True)
    for name in ("GenBkBasR.ttf", "GenBkBasB.ttf", "OFL.txt"):
        shutil.copy(HERE / "fonts" / name, fonts / name)
    images = out / "images"
    images.mkdir(exist_ok=True)
    for image in (HERE / "images").iterdir():
        if image.is_file():
            shutil.copy(image, images / image.name)
    shutil.copy(REPO / "frontend/cmake/linux/icons/obs-logo-512.png", out / "icon.png")
    write_language(out, "", ENGLISH, "en", "", "en", "Deutsch")
    write_language(out, "de", GERMAN, "de", "../", "de", "English")
    (out / "installieren.html").write_text(
        redirect("de/installieren.html", "Installieren"),
        encoding="utf-8",
    )
    (out / "aufnahmen.html").write_text(
        redirect("de/aufnahmen.html", "Aufnahmen"),
        encoding="utf-8",
    )


if __name__ == "__main__":
    main()

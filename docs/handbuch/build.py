#!/usr/bin/env python3
"""Write the FX Studio handbook as a directory of static files."""

import argparse
import shutil
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]

PAGES = [
    ("index.html", "Überblick", "FX Studio", "start.html"),
    ("installieren.html", "Installieren", "Installieren", "installieren.html"),
    ("aufnahmen.html", "Aufnahmen", "Aufnahmen", "aufnahmen.html"),
    ("cloud.html", "Cloud", "Cloud", "cloud.html"),
    ("updates.html", "Updates", "Updates", "updates.html"),
]


def render(current, heading, body):
    links = []
    for filename, label, _heading, _source in PAGES:
        mark = ' aria-current="page"' if filename == current else ""
        links.append(
            f'<a href="{filename}"{mark}>'
            f'<span class="lamp" aria-hidden="true"></span>{label}</a>'
        )
    document_title = "FX Studio" if current == "index.html" else f"{heading} · FX Studio"
    nav = "\n".join(links)
    return f"""<!DOCTYPE html>
<html lang="de">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{document_title}</title>
<link rel="stylesheet" href="site.css">
<link rel="icon" href="icon.png">
</head>
<body>
<a class="skip" href="#text">Zum Text</a>
<div class="frame">
<nav>
{nav}
</nav>
<main id="text">
<h1>{heading}</h1>
{body}
<p class="source"><a href="https://github.com/fbfeix/fx-studio">Quelle im Repository</a></p>
</main>
</div>
</body>
</html>
"""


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
    shutil.copy(
        REPO / "frontend/cmake/linux/icons/obs-logo-512.png",
        out / "icon.png",
    )
    for filename, _label, heading, source in PAGES:
        body = (HERE / "pages" / source).read_text(encoding="utf-8").strip()
        (out / filename).write_text(render(filename, heading, body), encoding="utf-8")


if __name__ == "__main__":
    main()

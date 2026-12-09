#!/usr/bin/env bash
# The app icons are the OBS FX mark, and the shipped SVG has no provenance blob.
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)

python3 - "${root}" <<'PY'
import sys
from pathlib import Path

from PIL import Image

root = Path(sys.argv[1])


def text(rel):
    return (root / rel).read_text()


def require_mark(rel, paused=False):
    body = text(rel)
    assert 'id="fx"' in body, rel
    assert "#ff6a5c" in body and "#e0263f" in body, rel
    assert "c2pa" not in body, rel
    if paused:
        assert "#ffff00" in body, rel


require_mark("frontend/cmake/linux/icons/obs-logo-scalable.svg")
require_mark("frontend/forms/images/obs_macos.svg")
require_mark("frontend/forms/images/obs_paused_macos.svg", paused=True)


def open_image(rel, size):
    image = Image.open(root / rel)
    assert image.size == size, (rel, image.size)
    return image.convert("RGBA")


def count_red(image):
    count = 0
    for red, green, blue, alpha in image.getdata():
        if alpha > 200 and red > 200 and green < 120 and blue < 110:
            count += 1
    return count


def count_yellow(image):
    count = 0
    for red, green, blue, alpha in image.getdata():
        if alpha > 200 and red > 240 and green > 240 and blue < 40:
            count += 1
    return count


logo = open_image("frontend/cmake/linux/icons/obs-logo-256.png", (256, 256))
open_image("frontend/cmake/linux/icons/obs-logo-128.png", (128, 128))
open_image("frontend/cmake/linux/icons/obs-logo-512.png", (512, 512))
window = open_image("frontend/forms/images/obs.png", (256, 256))
paused = open_image("frontend/forms/images/obs_paused.png", (256, 256))
open_image(
    "frontend/cmake/macos/Assets.xcassets/AppIcon.appiconset/icon_16x16.png",
    (16, 16),
)
open_image(
    "frontend/cmake/macos/Assets.xcassets/AppIcon.appiconset/icon_512x512@2x.png",
    (1024, 1024),
)

assert count_red(logo) > 500, count_red(logo)
assert count_red(window) > 500, count_red(window)
assert count_red(paused) > 200, count_red(paused)
assert count_yellow(paused) > 1000, count_yellow(paused)

icns = (root / "cmake/macos/resources/AppIcon.icns").read_bytes()
assert icns[:4] == b"icns"
assert b"PNG" in icns

ico_paths = [
    "frontend/cmake/windows/obs-studio.ico",
    "cmake/bundle/windows/obs-studio.ico",
    "plugins/obs-vst3/cmake/windows/obs-studio.ico",
]
blobs = [(root / path).read_bytes() for path in ico_paths]
assert blobs[0] == blobs[1] == blobs[2]
icon = Image.open(root / ico_paths[0])
assert max(icon.size) >= 256, icon.size

print("obs fx icons ok", count_red(logo), count_yellow(paused))
PY

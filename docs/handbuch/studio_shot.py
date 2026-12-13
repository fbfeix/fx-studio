#!/usr/bin/env python3
"""Capture the FX Studio window from one still image in an isolated home.

The preview is a picture shipped with this repository. The scene never
contains a screen, window, or camera source, and the process never reads
the real home directory. A virtual display is mandatory.
"""

import json
import os
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import time
import zlib
from pathlib import Path

ALLOWED_SOURCE_IDS = frozenset({"scene", "image_source"})
FORBIDDEN_SOURCE_IDS = frozenset(
    {
        "monitor_capture",
        "display_capture",
        "xshm_input",
        "pipewire-screen-capture-source",
        "screen_capture",
        "screen_capture_source",
        "window_capture",
        "xcomposite_input",
        "v4l2_input",
        "av_capture_input",
        "dshow_input",
        "browser_source",
        "ffmpeg_source",
        "wasapi_input_capture",
        "wasapi_output_capture",
        "pulse_input_capture",
        "pulse_output_capture",
        "pulse_input",
        "pulse_output",
        "alsa_input_capture",
        "alsa_output_capture",
        "coreaudio_input_capture",
        "coreaudio_output_capture",
        "sck_audio_capture",
        "audio_capture",
    }
)

COLLECTION = "Studio"
PROFILE = "Studio"
SCENE = "Bild"
SOURCE = "Logo"
RECORDING_DIR_NAME = "Studio"
IMAGE_UUID = "11111111-1111-4111-8111-111111111111"
SCENE_UUID = "22222222-2222-4222-8222-222222222222"


class UnsafeShot(Exception):
    """The shot would show a desktop, a camera, or a personal path."""


def _png_chunk(tag, data):
    checksum = zlib.crc32(tag + data) & 0xFFFFFFFF
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", checksum)


def _solid_png(width, height, rgb):
    pixel = bytes(rgb)
    raw = b"".join(b"\x00" + pixel * width for _ in range(height))
    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n"
        + _png_chunk(b"IHDR", header)
        + _png_chunk(b"IDAT", zlib.compress(raw, 9))
        + _png_chunk(b"IEND", b"")
    )


def _source(source_id, name, uuid, settings):
    return {
        "id": source_id,
        "versioned_id": source_id,
        "name": name,
        "uuid": uuid,
        "settings": settings,
        "mixers": 0,
        "sync": 0,
        "flags": 0,
        "volume": 1.0,
        "balance": 0.5,
        "enabled": True,
        "muted": False,
        "push-to-mute": False,
        "push-to-talk": False,
        "hotkeys": {},
        "deinterlace_mode": 0,
        "deinterlace_field_order": 0,
        "monitoring_type": 0,
        "private_settings": {},
    }


def _walk(node):
    if isinstance(node, dict):
        yield node
        for value in node.values():
            yield from _walk(value)
    elif isinstance(node, list):
        for item in node:
            yield from _walk(item)


def validate_collection(collection, home):
    home = Path(home).resolve()
    sources = collection.get("sources") if isinstance(collection, dict) else None
    if not sources:
        raise UnsafeShot("studio shot has no sources")
    stills = []
    for source in sources:
        source_id = source.get("id")
        if source_id in FORBIDDEN_SOURCE_IDS or source_id not in ALLOWED_SOURCE_IDS:
            raise UnsafeShot(f"studio shot source is not a still image ({source_id})")
    for node in _walk(collection):
        source_id = node.get("id")
        if source_id in FORBIDDEN_SOURCE_IDS:
            raise UnsafeShot(f"studio shot source is not a still image ({source_id})")
        file_name = node.get("settings", {}).get("file") if isinstance(node.get("settings"), dict) else None
        if node.get("id") == "image_source":
            if not file_name:
                raise UnsafeShot("studio shot image has no file")
            path = Path(file_name)
            if not path.is_absolute():
                raise UnsafeShot("studio shot image path is relative")
            try:
                path.resolve().relative_to(home)
            except ValueError:
                raise UnsafeShot("studio shot image lives outside the isolated home") from None
            stills.append(path)
        for value in node.values():
            if isinstance(value, str) and "/home/" in value:
                raise UnsafeShot("studio shot names a home directory")
    if len(stills) != 1:
        raise UnsafeShot("studio shot must contain exactly one still")
    return stills[0]


def build_collection(still):
    still = Path(still).resolve()
    image = _source(
        "image_source",
        SOURCE,
        IMAGE_UUID,
        {"file": str(still), "unload": False},
    )
    scene = _source(
        "scene",
        SCENE,
        SCENE_UUID,
        {
            "id_counter": 1,
            "custom_size": False,
            "items": [
                {
                    "name": SOURCE,
                    "source_uuid": IMAGE_UUID,
                    "visible": True,
                    "locked": True,
                    "rot": 0.0,
                    "pos": {"x": 0.0, "y": 0.0},
                    "scale": {"x": 1.0, "y": 1.0},
                    "align": 5,
                    "bounds_type": 2,
                    "bounds_align": 0,
                    "bounds": {"x": 1920.0, "y": 1080.0},
                    "bounds_crop": False,
                    "crop_left": 0,
                    "crop_top": 0,
                    "crop_right": 0,
                    "crop_bottom": 0,
                    "id": 1,
                    "group_item_backup": False,
                    "scale_filter": "disable",
                    "blend_method": "default",
                    "blend_type": "normal",
                    "private_settings": {},
                }
            ],
        },
    )
    return {
        "name": COLLECTION,
        "version": 1,
        "current_scene": SCENE,
        "current_program_scene": SCENE,
        "scene_order": [{"name": SCENE}],
        "sources": [image, scene],
        "groups": [],
        "transitions": [],
        "quick_transitions": [],
        "current_transition": "Fade",
        "transition_duration": 300,
        "preview_locked": True,
        "saved_projectors": [],
        "scaling_enabled": False,
        "scaling_level": 0,
        "scaling_off_x": 0.0,
        "scaling_off_y": 0.0,
    }


def _require_tmp(home):
    home = Path(home).resolve()
    if Path("/tmp") not in home.parents:
        raise UnsafeShot("studio shot home must be under /tmp")
    return home


def render_still(logo, destination, require_logo=False):
    destination = Path(destination)
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_bytes(_solid_png(1920, 1080, (0x14, 0x18, 0x1D)))
    convert = shutil.which("convert")
    if convert is None:
        if require_logo:
            raise UnsafeShot("studio shot needs ImageMagick to place the logo")
        return destination
    logo = Path(logo)
    if not logo.is_file():
        raise UnsafeShot("studio shot logo is missing")
    subprocess.run(
        [
            convert,
            str(destination),
            "(",
            str(logo),
            "-resize",
            "480x480",
            ")",
            "-gravity",
            "center",
            "-composite",
            str(destination),
        ],
        check=True,
    )
    return destination


def _audit_tree(home):
    for path in home.rglob("*"):
        if not path.is_file() or path.suffix.lower() == ".png":
            continue
        text = path.read_text(encoding="utf-8")
        if "/home/" in text or "felix" in text.lower():
            raise UnsafeShot(f"studio shot config names a person or a home directory ({path.name})")
        for forbidden in FORBIDDEN_SOURCE_IDS:
            if forbidden in text:
                raise UnsafeShot(f"studio shot config names {forbidden}")


def write_home(home, logo, require_logo=False):
    home = _require_tmp(home)
    config_root = home / ".config"
    config = config_root / "obs-studio"
    still = render_still(logo, home / "still" / "still.png", require_logo=require_logo)
    scenes = config / "basic" / "scenes"
    profile = config / "basic" / "profiles" / PROFILE
    scenes.mkdir(parents=True)
    profile.mkdir(parents=True)
    (home / ".cache").mkdir(parents=True, exist_ok=True)
    (home / ".local" / "share").mkdir(parents=True, exist_ok=True)
    runtime = home / "run"
    runtime.mkdir(exist_ok=True)
    os.chmod(runtime, 0o700)
    (home / RECORDING_DIR_NAME).mkdir(exist_ok=True)
    collection = build_collection(still)
    validate_collection(collection, home)
    (scenes / f"{COLLECTION}.json").write_text(json.dumps(collection), encoding="utf-8")
    (config / "user.ini").write_text(
        "\n".join(
            [
                "[General]",
                "FirstRun=true",
                "",
                "[Basic]",
                f"SceneCollection={COLLECTION}",
                f"SceneCollectionFile={COLLECTION}.json",
                f"Profile={PROFILE}",
                f"ProfileDir={PROFILE}",
                "ConfigOnNewProfile=false",
                "",
            ]
        ),
        encoding="utf-8",
    )
    location = str(config_root)
    (config / "global.ini").write_text(
        "\n".join(
            [
                "[General]",
                "InfoIncrement=999999",
                "",
                "[Locations]",
                f"Configuration={location}",
                f"SceneCollections={location}",
                f"Profiles={location}",
                f"PluginManagerSettings={location}",
                "",
            ]
        ),
        encoding="utf-8",
    )
    (profile / "basic.ini").write_text(
        "\n".join(
            [
                "[General]",
                "Name=Studio",
                "",
                "[Output]",
                "Mode=Simple",
                "",
                "[SimpleOutput]",
                f"FilePath={RECORDING_DIR_NAME}",
                "",
                "[Video]",
                "BaseCX=1920",
                "BaseCY=1080",
                "OutputCX=1920",
                "OutputCY=1080",
                "",
            ]
        ),
        encoding="utf-8",
    )
    _audit_tree(home)
    return still


def isolated_environment(home, display):
    home = _require_tmp(home)
    if not isinstance(display, str) or len(display) < 2 or display[0] != ":":
        raise UnsafeShot("studio shot needs its own display")
    if not display[1:].isdigit():
        raise UnsafeShot("studio shot needs its own display")
    number = int(display[1:])
    if number < 20 or display == os.environ.get("DISPLAY"):
        raise UnsafeShot("studio shot refuses the current display")
    config = home / ".config"
    env = {
        "HOME": str(home),
        "XDG_CONFIG_HOME": str(config),
        "XDG_CACHE_HOME": str(home / ".cache"),
        "XDG_DATA_HOME": str(home / ".local" / "share"),
        "XDG_RUNTIME_DIR": str(home / "run"),
        "DISPLAY": display,
        "LANG": "de_DE.UTF-8",
        "LC_ALL": "de_DE.UTF-8",
        "QT_QPA_PLATFORM": "xcb",
        "LIBGL_ALWAYS_SOFTWARE": "1",
        "GALLIUM_DRIVER": "llvmpipe",
        "PATH": os.environ.get("PATH", "/usr/bin:/bin"),
        "USER": "studio",
        "LOGNAME": "studio",
    }
    for key in ("HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "XDG_DATA_HOME", "XDG_RUNTIME_DIR"):
        if "/home/" in env[key]:
            raise UnsafeShot("studio shot environment points at a home directory")
    return env


def studio_command(binary):
    binary = Path(binary)
    if not binary.is_absolute():
        raise UnsafeShot("studio shot binary must be an absolute path")
    return [
        str(binary),
        "--multi",
        "--disable-updater",
        "--disable-missing-files-check",
        "--collection",
        COLLECTION,
        "--profile",
        PROFILE,
        "--scene",
        SCENE,
    ]


def _choose_display():
    current = os.environ.get("DISPLAY")
    for number in range(97, 110):
        display = f":{number}"
        if display == current or Path(f"/tmp/.X11-unix/X{number}").exists():
            continue
        return display
    raise UnsafeShot("studio shot found no free virtual display")


def _stop(process):
    if process is None or process.poll() is not None:
        return
    try:
        os.killpg(process.pid, signal.SIGTERM)
    except ProcessLookupError:
        return
    try:
        process.wait(timeout=5)
    except subprocess.TimeoutExpired:
        os.killpg(process.pid, signal.SIGKILL)
        process.wait(timeout=5)


def _wait_for_window(env, timeout):
    deadline = time.time() + timeout
    while time.time() < deadline:
        found = subprocess.run(
            ["xdotool", "search", "--name", "FX Studio"],
            env=env,
            text=True,
            capture_output=True,
            check=False,
        )
        best = None
        best_area = 0
        for window in found.stdout.split():
            info = subprocess.run(
                ["xwininfo", "-id", window],
                env=env,
                text=True,
                capture_output=True,
                check=False,
            )
            width = height = 0
            for line in info.stdout.splitlines():
                if "Width:" in line:
                    width = int(line.split()[-1])
                elif "Height:" in line:
                    height = int(line.split()[-1])
            if width * height > best_area:
                best = window
                best_area = width * height
        if best and best_area >= 400 * 300:
            return best
        time.sleep(0.4)
    raise UnsafeShot("studio shot did not open a window")


def _png_size(path):
    header = Path(path).read_bytes()[16:24]
    return int.from_bytes(header[:4], "big"), int.from_bytes(header[4:], "big")


def capture(binary, output, display=None):
    output = Path(output)
    logo = Path(__file__).resolve().parents[2] / "frontend/cmake/linux/icons/obs-logo-512.png"
    display = display or _choose_display()
    xvfb_bin = shutil.which("Xvfb")
    if xvfb_bin is None:
        raise UnsafeShot("Xvfb is not installed")
    if shutil.which("import") is None or shutil.which("xdotool") is None:
        raise UnsafeShot("studio shot needs ImageMagick import and xdotool")
    with tempfile.TemporaryDirectory(prefix="fx-studio-shot-", dir="/tmp") as raw:
        home = Path(raw)
        write_home(home, logo, require_logo=True)
        env = isolated_environment(home, display)
        xvfb_env = os.environ.copy()
        xvfb_env.pop("DISPLAY", None)
        xvfb = subprocess.Popen(
            [xvfb_bin, display, "-screen", "0", "1680x1050x24", "-nolisten", "tcp", "-ac"],
            env=xvfb_env,
            start_new_session=True,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        studio = None
        log_handle = None
        try:
            deadline = time.time() + 5
            socket = Path(f"/tmp/.X11-unix/X{display[1:]}")
            while not socket.exists():
                if time.time() > deadline or xvfb.poll() is not None:
                    raise UnsafeShot("virtual display did not start")
                time.sleep(0.1)
            log_handle = (home / "studio.log").open("w", encoding="utf-8")
            studio = subprocess.Popen(
                studio_command(binary),
                env=env,
                cwd=home,
                start_new_session=True,
                stdout=log_handle,
                stderr=subprocess.STDOUT,
            )
            window = _wait_for_window(env, timeout=40)
            subprocess.run(
                ["xdotool", "windowsize", window, "1600", "980"],
                env=env,
                check=False,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            subprocess.run(
                ["xdotool", "windowmove", window, "0", "0"],
                env=env,
                check=False,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            time.sleep(2)
            if studio.poll() is not None:
                raise UnsafeShot("FX Studio closed before the picture was taken")
            output.parent.mkdir(parents=True, exist_ok=True)
            subprocess.run(
                ["import", "-display", display, "-window", window, str(output)],
                env=env,
                check=True,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            width, height = _png_size(output)
            if width < 1200 or height < 800:
                raise UnsafeShot(f"studio shot is too small ({width}x{height})")
        except Exception:
            log = home / "studio.log"
            if log.is_file():
                lines = log.read_text(encoding="utf-8", errors="replace").splitlines()
                tail = "\n".join(lines[-30:])
                if tail:
                    print(tail, file=sys.stderr)
            raise
        finally:
            if log_handle is not None:
                log_handle.close()
            _stop(studio)
            _stop(xvfb)


def _default_binary():
    chosen = os.environ.get("FX_STUDIO_BIN")
    if chosen:
        return Path(chosen)
    for candidate in (Path("/usr/local/bin/fx-studio"), Path("/usr/bin/fx-studio")):
        if candidate.is_file():
            return candidate
    raise SystemExit("fx-studio is not installed")


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    repo = Path(__file__).resolve().parents[2]
    logo = repo / "frontend/cmake/linux/icons/obs-logo-512.png"
    if argv == ["--check"]:
        with tempfile.TemporaryDirectory(prefix="fx-studio-shot-", dir="/tmp") as raw:
            write_home(Path(raw), logo, require_logo=False)
        print("studio shot ok")
        return 0
    if len(argv) == 2 and argv[0] == "--capture":
        capture(_default_binary(), Path(argv[1]))
        print(argv[1])
        return 0
    raise SystemExit("usage: studio_shot.py --check | --capture OUTPUT.png")


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except UnsafeShot as error:
        raise SystemExit(str(error)) from None

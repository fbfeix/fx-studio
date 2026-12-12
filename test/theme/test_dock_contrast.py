#!/usr/bin/env python3
"""The properties label stays readable without a gray frame.

Disabled Eigenschaften text has to stay light. The context bar, its
buttons, and the two bottom docks must not grow a light border.
"""

import re
import sys
from pathlib import Path

THEME = Path(__file__).resolve().parents[2] / "frontend" / "data" / "themes" / "Yami.obt"
MIN_TEXT = 4.5


def linear(channel):
    value = channel / 255.0
    if value <= 0.04045:
        return value / 12.92
    return ((value + 0.055) / 1.055) ** 2.4


def luminance(hex_color):
    red, green, blue = (int(hex_color[i : i + 2], 16) for i in (1, 3, 5))
    return 0.2126 * linear(red) + 0.7152 * linear(green) + 0.0722 * linear(blue)


def contrast(left, right):
    lighter = max(luminance(left), luminance(right))
    darker = min(luminance(left), luminance(right))
    return (lighter + 0.05) / (darker + 0.05)


def theme_vars(text):
    block = re.search(r"@OBSThemeVars\s*\{", text)
    if not block:
        raise SystemExit("theme variables missing")
    body, _ = balanced(text, block.end() - 1)
    found = {}
    for name, value in re.findall(r"(--[A-Za-z0-9_]+)\s*:\s*([^;]+);", body):
        found[name] = value.strip()
    return found


def balanced(text, open_brace):
    depth = 0
    for index in range(open_brace, len(text)):
        if text[index] == "{":
            depth += 1
        elif text[index] == "}":
            depth -= 1
            if depth == 0:
                return text[open_brace + 1 : index], index + 1
    raise SystemExit("unbalanced brace")


def blocks(text):
    parsed = []
    index = 0
    while True:
        start = text.find("{", index)
        if start < 0:
            break
        selector = text[index:start]
        selector = re.sub(r"/\*.*?\*/", "", selector, flags=re.S).strip()
        body, index = balanced(text, start)
        if selector.startswith("@") or not selector:
            continue
        parsed.append((selector, body))
    return parsed


def declaration(body, prop):
    match = re.search(rf"(?:^|;)\s*{prop}\s*:\s*([^;]+);", body)
    if not match:
        return None
    return match.group(1).strip()


def color_of(value, variables):
    if value is None:
        return None
    named = re.search(r"var\((--[A-Za-z0-9_]+)\)", value)
    solid = re.search(r"(#[0-9A-Fa-f]{6})", value)
    if named is None:
        return solid.group(1).lower() if solid else None
    seen = set()
    current = named.group(1)
    while current in variables:
        if current in seen:
            return None
        seen.add(current)
        nxt = variables[current].strip()
        if re.fullmatch(r"#[0-9A-Fa-f]{6}", nxt):
            return nxt.lower()
        ref = re.fullmatch(r"var\((--[A-Za-z0-9_]+)\)", nxt)
        if not ref:
            return None
        current = ref.group(1)
    return None


def rule(parsed, selector):
    for candidate, body in parsed:
        parts = [part.strip() for part in candidate.split(",")]
        if selector in parts:
            return body
    return None


def forbid_frame(label, body):
    if body is None:
        return
    border = declaration(body, "border")
    if border and border not in ("none", "0", "0px"):
        raise SystemExit(f"{label}: gray frame still set ({border})")


def require_text(label, ink, surface):
    if ink is None or surface is None:
        raise SystemExit(f"{label}: missing color")
    ratio = contrast(ink, surface)
    if ratio < MIN_TEXT:
        raise SystemExit(f"{label}: contrast {ratio:.2f} is below {MIN_TEXT:.1f} ({ink} on {surface})")
    print(f"{label}: {ratio:.2f}")


def main():
    text = THEME.read_text(encoding="utf-8")
    variables = theme_vars(text)
    parsed = blocks(text)
    window = color_of("var(--bg_window)", variables)

    bar = rule(parsed, "#contextContainer")
    if bar is None:
        raise SystemExit("context bar rule missing")
    forbid_frame("context bar", bar)
    bar_bg = color_of(declaration(bar, "background-color"), variables)
    if bar_bg is None or bar_bg == window:
        raise SystemExit("context bar still uses the window color")

    buttons = rule(parsed, "#contextContainer QPushButton")
    forbid_frame("Eigenschaften button", buttons)
    disabled = rule(parsed, "#contextContainer QPushButton:disabled")
    forbid_frame("disabled Eigenschaften button", disabled)
    text_color = color_of(declaration(disabled, "color"), variables) if disabled else None
    button_bg = color_of(declaration(disabled, "background-color"), variables) if disabled else None
    require_text("Eigenschaften text", text_color, button_bg)

    if rule(parsed, '#contextContainer QFrame[frameShape="5"]') is not None:
        raise SystemExit("context bar still draws its own separator")

    for edge in ("margin-top", "margin-bottom"):
        margin = declaration(buttons, edge) if buttons else None
        if margin not in ("0", "0px"):
            raise SystemExit(f"context buttons are still clipped vertically ({edge}={margin})")

    def min_width(selector):
        body = rule(parsed, selector)
        value = declaration(body, "min-width") if body else None
        if value is None or not value.endswith("px"):
            raise SystemExit(f"{selector} has no fixed minimum width")
        return int(value[:-2])

    if min_width("QPushButton#sourcePropertiesButton") < 150:
        raise SystemExit("Eigenschaften is still cut off")
    if min_width("QPushButton#sourceFiltersButton") < 90:
        raise SystemExit("Filter is still cut off")
    properties_icon = declaration(rule(parsed, "QPushButton#sourcePropertiesButton"), "icon-size")
    if properties_icon != "16px":
        raise SystemExit("Eigenschaften icon still covers the label")

    close_button = rule(parsed, "QDockWidget::close-button")
    float_button = rule(parsed, "QDockWidget::float-button")
    if close_button is None or float_button is None or close_button == float_button:
        raise SystemExit("dock close and float icons still share one box")
    if declaration(close_button, "right") != "2px" or declaration(float_button, "right") != "24px":
        raise SystemExit("dock close and float icons still sit on each other")

    for dock in ("#controlsDock", "#transitionsDock"):
        if rule(parsed, f"{dock}::title") is not None or rule(parsed, f"{dock} > QWidget") is not None:
            raise SystemExit(f"{dock} still has its own frame")

    controls = rule(parsed, "#controlsFrame QPushButton")
    forbid_frame("control buttons", controls)

    return 0


if __name__ == "__main__":
    sys.exit(main())

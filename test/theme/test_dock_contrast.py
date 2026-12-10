#!/usr/bin/env python3
"""Contrast of the source bar and the two bottom docks in the Yami theme.

The properties row sits on the window color, and a disabled Eigenschaften
button uses that same color, so the row disappears. Scene transitions and
controls need an edge that stays visible on the dock body.
"""

import re
import sys
from pathlib import Path

THEME = Path(__file__).resolve().parents[2] / "frontend" / "data" / "themes" / "Yami.obt"
MIN_EDGE = 3.0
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


def require_edge(label, edge, surface, minimum=MIN_EDGE):
    if edge is None or surface is None:
        raise SystemExit(f"{label}: missing color")
    ratio = contrast(edge, surface)
    if ratio < minimum:
        raise SystemExit(f"{label}: contrast {ratio:.2f} is below {minimum:.1f} ({edge} on {surface})")
    print(f"{label}: {ratio:.2f}")


def main():
    text = THEME.read_text(encoding="utf-8")
    variables = theme_vars(text)
    parsed = blocks(text)
    window = color_of("var(--bg_window)", variables)
    base = color_of("var(--bg_base)", variables)

    bar = rule(parsed, "#contextContainer")
    bar_bg = color_of(declaration(bar, "background-color"), variables) if bar else None
    bar_edge = color_of(declaration(bar, "border"), variables) if bar else None
    require_edge("context bar edge", bar_edge, window)

    disabled = rule(parsed, "#contextContainer QPushButton:disabled")
    text_color = color_of(declaration(disabled, "color"), variables) if disabled else None
    button_bg = color_of(declaration(disabled, "background-color"), variables) if disabled else None
    button_edge = color_of(declaration(disabled, "border"), variables) if disabled else None
    require_edge("Eigenschaften text", text_color, button_bg, MIN_TEXT)
    require_edge("Eigenschaften edge", button_edge, bar_bg)

    separator = rule(parsed, '#contextContainer QFrame[frameShape="5"]')
    separator_color = color_of(declaration(separator, "background-color"), variables) if separator else None
    require_edge("context separator", separator_color, bar_bg)

    for dock in ("#controlsDock", "#transitionsDock"):
        title = rule(parsed, f"{dock}::title")
        body = rule(parsed, f"{dock} > QWidget")
        title_edge = color_of(declaration(title, "border"), variables) if title else None
        body_bg = color_of(declaration(body, "background-color"), variables) if body else None
        body_edge = color_of(declaration(body, "border"), variables) if body else None
        surface = body_bg or base
        require_edge(f"{dock} title", title_edge, surface)
        require_edge(f"{dock} frame", body_edge, surface)

    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Qt 6.4 cannot pass values through QMetaObject::invokeMethod to a member pointer.

That overload arrived in Qt 6.5. A pointer-to-member call may still carry a
connection type. Anything after that has to be queued by a lambda instead.
"""

import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SKIP_FILES = {
    # Windows-only. Uses qReturnArg, which is itself a Qt 6.5 API.
    "frontend/utility/AutoUpdateThread.cpp",
}
SKIP_DIRS = {".git", ".deps"}


def extract_calls(text):
    key = "QMetaObject::invokeMethod"
    index = 0
    while True:
        start = text.find(key, index)
        if start < 0:
            return
        open_paren = text.find("(", start)
        if open_paren < 0:
            return
        depth = 0
        angle = 0
        quote = ""
        escaped = False
        for pos in range(open_paren, len(text)):
            char = text[pos]
            if quote:
                if escaped:
                    escaped = False
                elif char == "\\":
                    escaped = True
                elif char == quote:
                    quote = ""
                continue
            if char in "\"'":
                quote = char
                continue
            if char == "(":
                depth += 1
            elif char == ")":
                depth -= 1
                if depth == 0:
                    yield text.count("\n", 0, start) + 1, text[start : pos + 1]
                    index = pos + 1
                    break
            elif char == "<" and depth > 0:
                angle += 1
            elif char == ">" and depth > 0 and angle:
                angle -= 1
        else:
            return


def split_args(call):
    inner = call[call.find("(") + 1 : -1]
    args = []
    current = []
    depth = 0
    angle = 0
    quote = ""
    escaped = False
    for char in inner:
        if quote:
            current.append(char)
            if escaped:
                escaped = False
            elif char == "\\":
                escaped = True
            elif char == quote:
                quote = ""
            continue
        if char in "\"'":
            quote = char
            current.append(char)
            continue
        if char in "([{":
            depth += 1
        elif char in ")]}":
            depth -= 1
        elif char == "<" and depth == 0:
            angle += 1
        elif char == ">" and depth == 0 and angle:
            angle -= 1
        if char == "," and depth == 0 and angle == 0:
            args.append("".join(current).strip())
            current = []
        else:
            current.append(char)
    tail = "".join(current).strip()
    if tail:
        args.append(tail)
    return args


def is_member_pointer(arg):
    compact = "".join(arg.split())
    return "::" in compact and ("&" in compact or "qOverload" in compact)


def is_connection(arg):
    compact = "".join(arg.split())
    return "Connection" in compact or "WaitConnection" in compact


def main():
    failures = []
    for path in ROOT.rglob("*"):
        if not path.is_file() or path.suffix not in {".cpp", ".hpp", ".h", ".mm"}:
            continue
        if any(part in SKIP_DIRS or part.startswith("build") for part in path.parts):
            continue
        relative = path.relative_to(ROOT).as_posix()
        if relative in SKIP_FILES:
            continue
        text = path.read_text(errors="ignore")
        if "QMetaObject::invokeMethod" not in text:
            continue
        for line, call in extract_calls(text):
            args = split_args(call)
            if len(args) < 3 or not is_member_pointer(args[1]):
                continue
            values = args[3:] if is_connection(args[2]) else args[2:]
            if values:
                failures.append(f"{relative}:{line}")
    if failures:
        print("Qt 6.4 cannot pass these member-pointer arguments:", file=sys.stderr)
        print("\n".join(failures), file=sys.stderr)
        return 1
    print(f"qt 6.4 invokeMethod ok ({ROOT.name})")
    return 0


if __name__ == "__main__":
    sys.exit(main())

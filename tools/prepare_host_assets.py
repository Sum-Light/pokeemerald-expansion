#!/usr/bin/env python3
"""Prepare every asset referenced by INCGFX macros for the host preprocessor."""

from __future__ import annotations

import argparse
import re
import subprocess
import tempfile
from pathlib import Path


INCGFX = re.compile(
    r'INCGFX_(U8|U16|U32|COMP)\s*\(\s*"([^"]+)"\s*,\s*"([^"]*)"'
    r'(?:\s*,\s*"([^"]*)")?'
)


def strip_c_comments(text: str) -> str:
    """Remove C/C++ comments while preserving quoted INCGFX arguments."""
    output: list[str] = []
    index = 0
    quote = None
    escaped = False
    while index < len(text):
        char = text[index]
        next_char = text[index + 1] if index + 1 < len(text) else ""
        if quote is not None:
            output.append(char)
            if escaped:
                escaped = False
            elif char == "\\":
                escaped = True
            elif char == quote:
                quote = None
            index += 1
        elif char in ('"', "'"):
            quote = char
            output.append(char)
            index += 1
        elif char == "/" and next_char == "/":
            newline = text.find("\n", index + 2)
            if newline < 0:
                break
            output.append("\n")
            index = newline + 1
        elif char == "/" and next_char == "*":
            end = text.find("*/", index + 2)
            if end < 0:
                break
            output.extend("\n" for _ in range(text[index:end + 2].count("\n")))
            index = end + 2
        else:
            output.append(char)
            index += 1
    return "".join(output)


def asset_target(kind: str, source: str, extension: str, arguments: str | None) -> str:
    suffix = "".join(c if c.isalnum() else "_" for c in (arguments or ""))
    if kind == "COMP":
        extension += ".smol"
    return f"build/assets/{source}{suffix}{extension}"


def find_targets(roots: tuple[Path, ...]) -> set[str]:
    targets: set[str] = set()
    for root in roots:
        if not root.exists():
            continue
        for path in root.rglob("*"):
            if path.suffix not in {".c", ".h", ".s", ".inc"}:
                continue
            try:
                text = path.read_text(encoding="utf-8")
            except UnicodeDecodeError:
                continue
            for kind, source, extension, arguments in INCGFX.findall(strip_c_comments(text)):
                targets.add(asset_target(kind, source, extension, arguments))
    return targets


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--list", action="store_true", help="print targets without invoking make")
    parser.add_argument("--dry-run", action="store_true", help="ask make to print commands only")
    args = parser.parse_args()

    targets = find_targets((Path("src"), Path("data"), Path("include")))

    ordered = sorted(targets)
    if args.list:
        print("\n".join(ordered))
        return 0
    print(f"Preparing {len(ordered)} host graphics assets...", flush=True)
    # Put the complete target list in a temporary makefile. A single make
    # invocation can then schedule the entire dependency graph in parallel;
    # repeatedly starting make for small batches defeats incremental builds.
    with tempfile.NamedTemporaryFile(
        mode="w", suffix=".mk", prefix="host-assets-", delete=False
    ) as handle:
        aggregate = Path(handle.name)
        handle.write(".PHONY: host-assets\n")
        handle.write("host-assets: \\\n")
        handle.write(" \\\n".join(ordered))
        handle.write("\n")
    try:
        command = [
            "make",
            f"-j{max(1, args.jobs)}",
            *(["-n"] if args.dry_run else []),
                "-f",
                "Makefile",
                "-f",
                str(aggregate),
                "SETUP_PREREQS=0",
                "host-assets",
        ]
        subprocess.run(command, check=True)
    finally:
        aggregate.unlink(missing_ok=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

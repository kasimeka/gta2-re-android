#!/usr/bin/env python3
"""Chromium/ungoogled-chromium style patch series manager."""

import argparse
import subprocess
import sys
from pathlib import Path


def read_series(patches_dir: Path) -> list[Path]:
    series_file = patches_dir / "series"
    if not series_file.is_file():
        sys.exit(f"Missing series file: {series_file}")
    patches = []
    for raw in series_file.read_text().splitlines():
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        p = patches_dir / line
        if not p.is_file():
            sys.exit(f"Patch listed in series not found: {p}")
        patches.append(p)
    return patches


def git_apply(src_dir: Path, patch_path: Path, extra_args: list[str]) -> None:
    cmd = ["git", "apply", "--whitespace=nowarn", *extra_args, str(patch_path.resolve())]
    res = subprocess.run(cmd, cwd=src_dir, capture_output=True, text=True)
    if res.returncode != 0:
        sys.stderr.write(f"FAILED: {' '.join(cmd)}\n{res.stderr}\n")
        sys.exit(res.returncode)


def main():
    parser = argparse.ArgumentParser(description="Apply/unapply/check patch series on build/src")
    parser.add_argument("action", choices=["apply", "unapply", "check", "list"])
    parser.add_argument("src_dir", type=Path)
    parser.add_argument("patches_dir", type=Path)
    args = parser.parse_args()

    patches = read_series(args.patches_dir)

    if args.action == "list":
        for p in patches:
            print(p.relative_to(args.patches_dir))
        return

    commands = {
        "check": (patches, ["--check"], f"All {len(patches)} patches apply cleanly."),
        "apply": (patches, [], f"Applied {len(patches)} patches."),
        "unapply": (list(reversed(patches)), ["-R"], f"Unapplied {len(patches)} patches."),
    }
    ordered, extra_args, summary = commands[args.action]
    for p in ordered:
        rel = p.relative_to(args.patches_dir)
        print(f"[{args.action}] {rel}")
        git_apply(args.src_dir, p, extra_args)
    print(summary)


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Chromium/ungoogled-chromium style patch series manager."""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile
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


def git_apply(src_dir: Path, patch_path: Path, extra_args: list[str], env: dict[str, str] | None = None) -> None:
    cmd = ["git", "apply", "--whitespace=nowarn", *extra_args, str(patch_path.resolve())]
    res = subprocess.run(cmd, cwd=src_dir, capture_output=True, text=True, env=env)
    if res.returncode != 0:
        sys.stderr.write(f"FAILED: {' '.join(cmd)}\n{res.stderr}\n")
        sys.exit(res.returncode)


def check(src_dir: Path, patches_dir: Path, patches: list[Path]) -> None:
    """Applies the series in order to a scratch index of the checked-out upstream commit; src_dir is not touched."""
    with tempfile.TemporaryDirectory() as scratch:
        env = {**os.environ, "GIT_INDEX_FILE": str(Path(scratch) / "index")}
        subprocess.run(["git", "read-tree", "HEAD"], cwd=src_dir, env=env, check=True)
        for p in patches:
            print(f"[check] {p.relative_to(patches_dir)}", flush=True)
            git_apply(src_dir, p, ["--cached"], env)
    print(f"All {len(patches)} patches apply cleanly in series.")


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

    if args.action == "check":
        check(args.src_dir, args.patches_dir, patches)
        return

    commands = {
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

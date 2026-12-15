#!/usr/bin/env python3
"""Chromium/ungoogled-chromium style patch series manager."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import subprocess
import sys
import tempfile
from dataclasses import dataclass
from enum import Enum
from pathlib import Path, PurePosixPath
from typing import TYPE_CHECKING, assert_never, cast

if TYPE_CHECKING:
    from collections.abc import Mapping


class Action(Enum):
    APPLY = "apply"
    UNAPPLY = "unapply"
    CHECK = "check"
    LIST = "list"


class Direction(Enum):
    FORWARD = "apply"
    REVERSE = "unapply"


def git_args(direction: Direction) -> tuple[str, ...]:
    match direction:
        case Direction.FORWARD:
            return ()
        case Direction.REVERSE:
            return ("-R",)
        case _:
            assert_never(direction)


def summary(direction: Direction, count: int) -> str:
    match direction:
        case Direction.FORWARD:
            return f"Applied {count} patches."
        case Direction.REVERSE:
            return f"Unapplied {count} patches."
        case _:
            assert_never(direction)


@dataclass(frozen=True)
class Show:
    entries: tuple[PurePosixPath, ...]


@dataclass(frozen=True)
class Check:
    entries: tuple[PurePosixPath, ...]


@dataclass(frozen=True)
class Patch:
    entries: tuple[PurePosixPath, ...]
    direction: Direction


type Plan = Show | Check | Patch


def parse_series(text: str) -> tuple[PurePosixPath, ...]:
    """Series entries in order; `#` starts a comment, blank lines are skipped."""
    lines = (raw.split("#", 1)[0].strip() for raw in text.splitlines())
    return tuple(PurePosixPath(line) for line in lines if line)


def plan(action: Action, entries: tuple[PurePosixPath, ...]) -> Plan:
    match action:
        case Action.LIST:
            return Show(entries)
        case Action.CHECK:
            return Check(entries)
        case Action.APPLY:
            return Patch(entries, Direction.FORWARD)
        case Action.UNAPPLY:
            return Patch(entries[::-1], Direction.REVERSE)
        case _:
            assert_never(action)


def read_series(patches_dir: Path) -> tuple[PurePosixPath, ...]:
    series_file = patches_dir / "series"
    if not series_file.is_file():
        sys.exit(f"Missing series file: {series_file}")
    entries = parse_series(series_file.read_text())
    missing = next((e for e in entries if not (patches_dir / e).is_file()), None)
    if missing is not None:
        sys.exit(f"Patch listed in series not found: {patches_dir / missing}")
    return entries


def git_apply(
    src_dir: Path, patch_path: Path, extra_args: tuple[str, ...], env: Mapping[str, str] | None = None
) -> None:
    cmd = ["git", "apply", "--whitespace=nowarn", *extra_args, str(patch_path.resolve())]
    res = subprocess.run(cmd, cwd=src_dir, capture_output=True, text=True, env=env, check=False)  # noqa: S603 no shell
    if res.returncode != 0:
        _ = sys.stderr.write(f"FAILED: {' '.join(cmd)}\n{res.stderr}\n")
        sys.exit(res.returncode)


def check(src_dir: Path, patches_dir: Path, entries: tuple[PurePosixPath, ...]) -> None:
    """Applies the series in order to a scratch index of the checked-out upstream commit; src_dir is not touched."""
    with tempfile.TemporaryDirectory() as scratch:
        env = {**os.environ, "GIT_INDEX_FILE": str(Path(scratch) / "index")}
        _ = subprocess.run(
            ["git", "read-tree", "HEAD"],  # noqa: S607 git comes from the dev shell's PATH
            cwd=src_dir,
            env=env,
            check=True,
        )
        for e in entries:
            print(f"[check] {e}", flush=True)
            git_apply(src_dir, patches_dir / e, ("--cached",), env)
    print(f"All {len(entries)} patches apply cleanly in series.")


def restore_mtimes(src_dir: Path) -> int:
    """The mtimes fetch_upstream.py noted before its reset (<src_dir>.prepare-mtimes.json), back on each file the
    series left the same, so ninja does not rebuild it; returns how many."""
    manifest = src_dir.parent / f"{src_dir.name}.prepare-mtimes.json"
    if not manifest.is_file():
        return 0
    entries = cast("dict[str, list[str | int]]", json.loads(manifest.read_text()))
    kept = 0
    for relative, (sha, mtime_ns) in entries.items():
        path = src_dir / relative
        if (
            isinstance(sha, str)
            and isinstance(mtime_ns, int)
            and path.is_file()
            and hashlib.sha256(path.read_bytes()).hexdigest() == sha
        ):
            os.utime(path, ns=(mtime_ns, mtime_ns))
            kept += 1
    manifest.unlink()
    return kept


def run(src_dir: Path, patches_dir: Path, steps: Plan) -> None:
    match steps:
        case Show(entries):
            for e in entries:
                print(e)
        case Check(entries):
            check(src_dir, patches_dir, entries)
        case Patch(entries, direction):
            for e in entries:
                print(f"[{direction.value}] {e}")
                git_apply(src_dir, patches_dir / e, git_args(direction))
            print(summary(direction, len(entries)))
            kept = restore_mtimes(src_dir)
            if kept > 0:
                print(f"Kept the mtimes of {kept} unchanged files.")
        case _:
            assert_never(steps)


class Args(argparse.Namespace):
    action: str = ""
    src_dir: Path = Path()
    patches_dir: Path = Path()


def main() -> None:
    parser = argparse.ArgumentParser(description="Apply/unapply/check patch series on build/src")
    _ = parser.add_argument("action", choices=[a.value for a in Action])
    _ = parser.add_argument("src_dir", type=Path)
    _ = parser.add_argument("patches_dir", type=Path)
    args = parser.parse_args(namespace=Args())

    run(args.src_dir, args.patches_dir, plan(Action(args.action), read_series(args.patches_dir)))


if __name__ == "__main__":
    main()

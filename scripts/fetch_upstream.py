#!/usr/bin/env python3
"""Fetch or upgrade upstream CriminalRETeam/gta2_re into build/src (Chromium-style)."""

from __future__ import annotations

import argparse
import dataclasses
import hashlib
import json
import re
import subprocess
import sys
from dataclasses import dataclass
from enum import Enum
from pathlib import Path
from typing import TYPE_CHECKING, assert_never, cast, override

if TYPE_CHECKING:
    from collections.abc import Sequence

ROOT = Path(__file__).resolve().parent.parent
UPSTREAM_JSON = ROOT / "upstream" / "pin.json"
BUILD_SRC = ROOT / "build" / "src"
# Each file's hash and mtime before the reset, for patches.py apply to keep the mtimes of the files it leaves the same
PREPARE_MTIMES = ROOT / "build" / "src.prepare-mtimes.json"
CASE_ALIASES = ROOT / "build" / "case-aliases"
PORT_SLICES = ROOT / "src" / "port"
DEFAULT_BRANCH = "master"

SOURCE_ALIASES: tuple[tuple[str, str], ...] = (("Fix16.hpp", "fix16.hpp"), ("Ang16.hpp", "ang16.hpp"))
SDK_ALIASES: tuple[tuple[str, str], ...] = (
    ("Windows.h", "windows.h"),
    ("WINDOWS.H", "windows.h"),
    ("Dinput.h", "dinput.h"),
    ("DINPUT.H", "dinput.h"),
    ("FSTREAM.H", "fstream.h"),
    ("stdafx.h", "stdafx.h"),
)


@dataclass(frozen=True)
class CommitSha:
    hex: str

    def __post_init__(self) -> None:
        if re.fullmatch(r"[0-9a-f]{40}", self.hex) is None:
            msg = f"not a 40-hex commit SHA: {self.hex!r}"
            raise ValueError(msg)

    @override
    def __str__(self) -> str:
        return self.hex


@dataclass(frozen=True)
class Upstream:
    repo: str
    commit: CommitSha
    branch: str

    @classmethod
    def from_json(cls, text: str) -> Upstream:
        raw = cast("object", json.loads(text))
        match raw:
            case {"repo": str(repo), "commit": str(commit), "branch": str(branch)}:
                return cls(repo, CommitSha(commit), branch)
            case {"repo": str(), "commit": str(), "branch": object()}:
                msg = '"branch" must be a string'
                raise ValueError(msg)
            case {"repo": str(repo), "commit": str(commit)}:
                return cls(repo, CommitSha(commit), DEFAULT_BRANCH)
            case _:
                msg = 'expected {"repo": str, "commit": str, "branch"?: str}'
                raise ValueError(msg)

    def to_json(self) -> str:
        return json.dumps({"repo": self.repo, "commit": str(self.commit), "branch": self.branch}, indent=2) + "\n"


class Mode(Enum):
    PINNED = "pinned"
    UPGRADE = "upgrade"


@dataclass(frozen=True)
class Alias:
    name: str
    target: Path


def fetch_ref(upstream: Upstream, mode: Mode) -> str:
    match mode:
        case Mode.PINNED:
            return str(upstream.commit)
        case Mode.UPGRADE:
            return upstream.branch
        case _:
            assert_never(mode)


def alias_plan(headers: Sequence[Path], sdk: Sequence[Path]) -> tuple[Alias, ...]:
    """Lowercase header aliases for Linux/Android toolchains, then fixed aliases; the first alias of a name wins."""
    by_name = {h.name: h for h in headers}
    sdk_by_name = {c.name: c for c in sdk}
    candidates = (
        *(Alias(h.name.lower(), h) for h in headers if h.name.lower() != h.name),
        *(Alias(name, by_name[target]) for name, target in SOURCE_ALIASES if target in by_name),
        *(Alias(name, sdk_by_name[target]) for name, target in SDK_ALIASES if target in sdk_by_name),
    )
    first: dict[str, Alias] = {}
    for a in candidates:
        _ = first.setdefault(a.name, a)
    return tuple(first.values())


def run(cmd: Sequence[str | Path], cwd: Path | None = None) -> None:
    print(f"+ {' '.join(str(c) for c in cmd)}")
    _ = subprocess.run(cmd, cwd=cwd, check=True)  # noqa: S603 the script's own git argument lists, no shell


def generate_case_aliases() -> None:
    src_dir = BUILD_SRC / "Source"
    if not src_dir.is_dir():
        return
    headers = [*src_dir.glob("*.hpp"), *src_dir.glob("*.h")]
    # The Windows SDK stand-ins: each slice's sdk/ folder (src/port/<slice>/sdk).
    sdk = [p for d in sorted(PORT_SLICES.glob("*/sdk")) for p in d.iterdir() if p.is_file()]
    CASE_ALIASES.mkdir(parents=True, exist_ok=True)
    for p in CASE_ALIASES.iterdir():
        if p.is_symlink() or p.is_file():
            p.unlink()
    for alias in alias_plan(headers, sdk):
        link = CASE_ALIASES / alias.name
        # Case-insensitive filesystems (macOS) fold names the plan keeps apart.
        if not link.exists():
            link.symlink_to(alias.target)
    print(f"Generated case aliases in {CASE_ALIASES}")


def remember_mtimes() -> None:
    """Notes each file's hash and mtime (PREPARE_MTIMES), so a re-prepare does not rebuild what stays the same."""
    if not BUILD_SRC.is_dir():
        return
    git_dir = BUILD_SRC / ".git"
    files = (p for p in BUILD_SRC.rglob("*") if p.is_file() and not p.is_symlink() and git_dir not in p.parents)
    entries = {
        str(p.relative_to(BUILD_SRC)): [hashlib.sha256(p.read_bytes()).hexdigest(), p.stat().st_mtime_ns] for p in files
    }
    _ = PREPARE_MTIMES.write_text(json.dumps(entries))


def load_upstream() -> Upstream:
    try:
        return Upstream.from_json(UPSTREAM_JSON.read_text())
    except ValueError as e:
        sys.exit(f"{UPSTREAM_JSON}: {e}")


class Args(argparse.Namespace):
    upgrade: bool = False
    local_mirror: str | None = None


def main() -> None:
    parser = argparse.ArgumentParser(description="Fetch upstream gta2_re source")
    _ = parser.add_argument(
        "--upgrade", action="store_true", help="Fetch latest upstream master and update upstream/pin.json"
    )
    _ = parser.add_argument("--local-mirror", type=str, default=None, help="Optional local git repo for fast cloning")
    args = parser.parse_args(namespace=Args())
    mode = Mode.UPGRADE if args.upgrade else Mode.PINNED

    upstream = load_upstream()
    source = args.local_mirror or "origin"

    BUILD_SRC.parent.mkdir(parents=True, exist_ok=True)

    if not (BUILD_SRC / ".git").exists():
        run(["git", "init", BUILD_SRC])
        run(["git", "remote", "add", "origin", upstream.repo], cwd=BUILD_SRC)
    else:
        run(["git", "remote", "set-url", "origin", upstream.repo], cwd=BUILD_SRC)

    run(["git", "fetch", "--depth", "1", source, fetch_ref(upstream, mode)], cwd=BUILD_SRC)
    remember_mtimes()
    run(["git", "checkout", "--force", "FETCH_HEAD"], cwd=BUILD_SRC)
    match mode:
        case Mode.PINNED:
            run(["git", "clean", "-fdx"], cwd=BUILD_SRC)
        case Mode.UPGRADE:
            rev_parse = subprocess.check_output(
                ["git", "rev-parse", "HEAD"],  # noqa: S607 git comes from the dev shell's PATH
                cwd=BUILD_SRC,
                text=True,
            )
            new_sha = CommitSha(rev_parse.strip())
            upstream = dataclasses.replace(upstream, commit=new_sha)
            _ = UPSTREAM_JSON.write_text(upstream.to_json())
            print(f"Upgraded upstream/pin.json to {new_sha}")
        case _:
            assert_never(mode)

    generate_case_aliases()
    print(f"Upstream ready at {BUILD_SRC} ({str(upstream.commit)[:10]})")


if __name__ == "__main__":
    main()

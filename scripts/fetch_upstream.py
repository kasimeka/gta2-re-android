#!/usr/bin/env python3
"""Fetch or upgrade upstream CriminalRETeam/gta2_re into build/src (Chromium-style)."""

import argparse
import json
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
UPSTREAM_JSON = ROOT / "upstream.json"
BUILD_SRC = ROOT / "build" / "src"
CASE_ALIASES = ROOT / "build" / "case-aliases"


def run(cmd, cwd=None):
    print(f"+ {' '.join(str(c) for c in cmd)}")
    subprocess.run(cmd, cwd=cwd, check=True)


def generate_case_aliases():
    """Create lowercase header symlinks for Linux/Android toolchains."""
    src_dir = BUILD_SRC / "Source"
    if not src_dir.is_dir():
        return
    CASE_ALIASES.mkdir(parents=True, exist_ok=True)
    for p in CASE_ALIASES.iterdir():
        if p.is_symlink() or p.is_file():
            p.unlink()
    for pat in ("*.hpp", "*.h"):
        for hdr in src_dir.glob(pat):
            low = hdr.name.lower()
            if low != hdr.name:
                link = CASE_ALIASES / low
                if not link.exists():
                    link.symlink_to(hdr)
    for alias, target in (("Fix16.hpp", "fix16.hpp"), ("Ang16.hpp", "ang16.hpp")):
        t = src_dir / target
        if t.exists():
            link = CASE_ALIASES / alias
            if not link.exists():
                link.symlink_to(t)
    compat_dir = ROOT / "port" / "compat"
    for alias, target in (
        ("Windows.h", compat_dir / "windows.h"),
        ("WINDOWS.H", compat_dir / "windows.h"),
        ("Dinput.h", compat_dir / "dinput.h"),
        ("DINPUT.H", compat_dir / "dinput.h"),
        ("FSTREAM.H", compat_dir / "fstream.h"),
        ("stdafx.h", compat_dir / "stdafx.h"),
    ):
        if target.exists():
            link = CASE_ALIASES / alias
            if not link.exists():
                link.symlink_to(target)
    print(f"Generated case aliases in {CASE_ALIASES}")


def main():
    parser = argparse.ArgumentParser(description="Fetch upstream gta2_re source")
    parser.add_argument("--upgrade", action="store_true", help="Fetch latest upstream master and update upstream.json")
    parser.add_argument("--local-mirror", type=str, default=None, help="Optional local git repo for fast cloning")
    args = parser.parse_args()

    cfg = json.loads(UPSTREAM_JSON.read_text())
    repo_url = args.local_mirror or cfg["repo"]
    commit = cfg["commit"]
    branch = cfg.get("branch", "master")

    BUILD_SRC.parent.mkdir(parents=True, exist_ok=True)

    if not (BUILD_SRC / ".git").exists():
        run(["git", "init", str(BUILD_SRC)])
        run(["git", "remote", "add", "origin", repo_url], cwd=BUILD_SRC)
    else:
        run(["git", "remote", "set-url", "origin", repo_url], cwd=BUILD_SRC)

    if args.upgrade:
        run(["git", "fetch", "--depth", "1", "origin", branch], cwd=BUILD_SRC)
        run(["git", "checkout", "--force", "FETCH_HEAD"], cwd=BUILD_SRC)
        new_sha = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=BUILD_SRC, text=True).strip()
        cfg["commit"] = new_sha
        UPSTREAM_JSON.write_text(json.dumps(cfg, indent=2) + "\n")
        print(f"Upgraded upstream.json to {new_sha}")
    else:
        run(["git", "fetch", "--depth", "1", "origin", commit], cwd=BUILD_SRC)
        run(["git", "checkout", "--force", "FETCH_HEAD"], cwd=BUILD_SRC)
        run(["git", "clean", "-fdx"], cwd=BUILD_SRC)

    generate_case_aliases()
    print(f"Upstream ready at {BUILD_SRC} ({cfg['commit'][:10]})")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Symbolize the allocation sites the allocation-check build logs (GTA2_ALLOC site lines in logcat)."""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

OUR_LIBRARY = "libgta2native.so"
SITE = re.compile(r"GTA2_ALLOC.*?site (?P<number>\d+) size=(?P<size>\d+):(?P<frames>.*)$")
FRAME = re.compile(r"(?P<library>\S+)\+0x(?P<offset>[0-9a-f]+)")
# The checker's own frames sit above every site: the unwinder, the report and the malloc wrapper.
CHECKER_FILE = "common/alloc_check.cpp"


@dataclass(frozen=True)
class Frame:
    library: str
    offset: int


@dataclass(frozen=True)
class Site:
    number: int
    size: int
    frames: tuple[Frame, ...]


def parse_sites(lines: list[str]) -> list[Site]:
    sites: list[Site] = []
    for line in lines:
        match = SITE.search(line)
        if match is None:
            continue
        frames = tuple(Frame(frame["library"], int(frame["offset"], 16)) for frame in FRAME.finditer(match["frames"]))
        sites.append(Site(int(match["number"]), int(match["size"]), frames))
    return sites


def symbolize(library: Path, offsets: list[int]) -> dict[int, str]:
    """One symbolizer run for every offset in our library: offset -> 'function  file:line' (inlined frames joined)."""
    if not offsets:
        return {}
    # A return address points past its call; one byte back lands on the call itself.
    query = "\n".join(f"0x{offset - 1:x}" for offset in offsets)
    output = subprocess.run(  # noqa: S603 the script's own argument list, no shell
        [  # noqa: S607 llvm-symbolizer comes from the dev shell's PATH
            "llvm-symbolizer",
            f"--obj={library}",
            "--functions=short",
            "--demangle",
            "--relative-address",
        ],
        input=query,
        capture_output=True,
        text=True,
        check=True,
    ).stdout
    blocks = output.strip("\n").split("\n\n")
    named: dict[int, str] = {}
    for offset, block in zip(offsets, blocks, strict=True):
        rows = block.splitlines()
        named[offset] = " <- ".join(
            f"{function}  {location.split('/port/')[-1]}"
            for function, location in zip(rows[::2], rows[1::2], strict=True)
        )
    return named


def describe(frame: Frame, named: dict[int, str]) -> str:
    if frame.library == OUR_LIBRARY:
        return named.get(frame.offset, f"{OUR_LIBRARY}+0x{frame.offset:x}")
    return f"{frame.library}+0x{frame.offset:x}"


class Args(argparse.Namespace):
    library: Path = Path()
    log: Path | None = None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    _ = parser.add_argument("library", type=Path, help=f"the unstripped {OUR_LIBRARY} the logging build was built with")
    _ = parser.add_argument("log", type=Path, nargs="?", help="saved logcat output (default: standard input)")
    args = parser.parse_args(namespace=Args())
    library = args.library
    log = args.log
    lines = log.read_text(errors="replace").splitlines() if log else sys.stdin.read().splitlines()
    sites = parse_sites(lines)
    offsets = sorted({frame.offset for site in sites for frame in site.frames if frame.library == OUR_LIBRARY})
    named = symbolize(library, offsets)
    for site in sites:
        shown = [describe(frame, named) for frame in site.frames]
        kept = [text for text in shown if CHECKER_FILE not in text and "_Unwind_" not in text]
        print(f"site {site.number}, {site.size} bytes")
        for text in kept:
            print(f"    {text}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

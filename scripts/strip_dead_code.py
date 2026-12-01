"""Cut the vendored functions and variables the library never uses, until none are left.

Each pass builds the dead-code-map variant (`-Pgta2.deadCodeMap=true`: unoptimised, no LTO, a link map), so every
function in use has its own section. A vendored definition is dead when the linker's --gc-sections dropped its
section, or, for an inline function, when no object emitted it at all. libclang finds each one in the source by its
mangled name; the definition, its declarations and the comment right above them are cut. Templates, virtual
functions, constexpr and defaulted or deleted functions are left alone.
"""

from __future__ import annotations

import argparse
import json
import re
import shlex
import subprocess
import sys
from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path
from typing import TYPE_CHECKING, cast

from scripts.clang_ast import Declaration, Kind, ParseError, Parser

if TYPE_CHECKING:
    from collections.abc import Iterable

ROOT = Path(__file__).resolve().parent.parent
VENDORED = ROOT / "port" / "third_party"
BUILD_DIRS = ROOT / "app" / ".cxx" / "RelWithDebInfo"
MAP_NAME = "gta2native.map"
# A kept input section in lld's map: `archive.a(member.o):(.text.name)` or `path/to/file.o:(.text.name)`.
KEPT = re.compile(r"\.o\)?:\((\.(?:text|data|bss|rodata)\.[^)]+)\)")
SECTION = re.compile(r"\]\s+(\.(?:text|data|bss|rodata)\.\S+)\s")
# The constructor and destructor variants one declaration mangles to.
VARIANTS = (("C1E", "C2E"), ("D0E", "D1E", "D2E"))


@dataclass(frozen=True)
class Symbols:
    # Symbols whose section the link kept (section names without their `.text.` style prefix).
    kept: frozenset[str]
    # Symbols of vendored sections the link dropped.
    dropped: frozenset[str]
    # Symbols any object of the build emitted a section for.
    emitted: frozenset[str]


def run(args: list[str]) -> str:
    return subprocess.run(args, cwd=ROOT, capture_output=True, text=True, check=True).stdout  # noqa: S603 own argument lists, no shell


def build() -> Path:
    _ = run(["gradle", "assembleRelease", "-Pgta2.deadCodeMap=true", "--console=plain", "-q"])
    maps = sorted(BUILD_DIRS.glob(f"*/arm64-v8a/{MAP_NAME}"), key=lambda p: p.stat().st_mtime)
    if not maps:
        sys.exit(f"no {MAP_NAME} under {BUILD_DIRS}: the dead-code-map build wrote none")
    return maps[-1].parent


def symbol_of(section: str) -> str:
    return section.split(".", 2)[2]


def object_sections(obj: Path) -> set[str]:
    return {symbol_of(m[1]) for m in SECTION.finditer(run(["llvm-readelf", "-S", "--wide", str(obj)]))}


def read_symbols(build_dir: Path) -> Symbols:
    kept = {symbol_of(m[1]) for m in KEPT.finditer((build_dir / MAP_NAME).read_text())}
    emitted: set[str] = set()
    vendored: set[str] = set()
    for obj in (build_dir / "CMakeFiles").rglob("*.o"):
        sections = object_sections(obj)
        emitted |= sections
        if str(VENDORED) in str(obj):
            vendored |= sections
    return Symbols(frozenset(kept), frozenset(vendored - kept), frozenset(emitted))


def compile_args(entry: dict[str, str]) -> list[str]:
    """The entry's compiler arguments for libclang: no compiler, output, dependency file or source."""
    kept: list[str] = []
    skip = False
    for arg in shlex.split(entry["command"])[1:]:
        if skip:
            skip = False
        elif arg in {"-o", "-MF", "-MT"}:
            skip = True
        elif arg not in {"-c", "-MD", entry["file"]}:
            kept.append(arg)
    return kept


def names_of(mangled: str) -> set[str]:
    for variants in VARIANTS:
        for variant in variants:
            if variant in mangled:
                return {mangled.replace(variant, other) for other in variants}
    return {mangled}


def dead(declaration: Declaration, symbols: Symbols) -> bool:
    match declaration.kind:
        case Kind.VARIABLE:
            return not declaration.compile_time and declaration.mangled in symbols.dropped
        case Kind.FUNCTION:
            if not declaration.is_definition or declaration.generic or declaration.compile_time:
                return False
            names = names_of(declaration.mangled)
            return not names & symbols.kept and (bool(names & symbols.dropped) or not names & symbols.emitted)


def widen(text: bytes, start: int, end: int) -> tuple[int, int]:
    """The cut (byte offsets, as libclang counts) grown to whole lines, a trailing semicolon and the comment lines
    right above it."""
    after = text[end:]
    stripped = after.lstrip(b" \t")
    if stripped.startswith(b";"):
        end += len(after) - len(stripped) + 1
    line_start = text.rfind(b"\n", 0, start) + 1
    if not text[line_start:start].strip():
        start = line_start
        while start > 0:
            above = text.rfind(b"\n", 0, start - 1) + 1
            line = text[above : start - 1].strip()
            if not (line.startswith((b"//", b"/*", b"*")) or line.endswith(b"*/")):
                break
            start = above
    newline = text.find(b"\n", end)
    if newline != -1 and not text[end:newline].strip():
        end = newline + 1
    return start, end


def merged(spans: Iterable[tuple[int, int]]) -> list[tuple[int, int]]:
    result: list[tuple[int, int]] = []
    for start, end in sorted(spans):
        if result and start <= result[-1][1]:
            result[-1] = (result[-1][0], max(result[-1][1], end))
        else:
            result.append((start, end))
    return result


def apply(cuts: Iterable[Declaration]) -> int:
    by_file: dict[Path, list[Declaration]] = defaultdict(list)
    for cut in cuts:
        by_file[cut.path].append(cut)
    for path, file_cuts in by_file.items():
        text = path.read_bytes()
        for start, end in reversed(merged(widen(text, cut.start, cut.end) for cut in file_cuts)):
            text = text[:start] + text[end:]
        _ = path.write_bytes(re.sub(rb"\n{3,}", b"\n\n", text))
    return sum(len(cuts) for cuts in by_file.values())


def one_pass() -> int:
    build_dir = build()
    symbols = read_symbols(build_dir)
    entries = cast("list[dict[str, str]]", json.loads((build_dir / "compile_commands.json").read_text()))
    parser = Parser()
    try:
        declarations = {
            declaration
            for entry in entries
            if entry["file"].startswith(str(VENDORED))
            for declaration in parser.declarations(Path(entry["file"]), compile_args(entry), VENDORED)
        }
    except ParseError as error:
        sys.exit(f"a vendored source does not parse, so its dead code can't be judged: {error}")
    # A name is dead once any file holds its dead definition; then each of its declarations goes too.
    dead_names = {d.mangled for d in declarations if dead(d, symbols)}
    for name in sorted(dead_names):
        print(f"dead: {name}")
    return apply(d for d in declarations if d.mangled in dead_names)


class Args(argparse.Namespace):
    # argparse leaves an attribute the namespace already has alone, so the default lives here.
    passes: int = 10


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    _ = parser.add_argument("--passes", type=int, help=f"most passes before giving up (default {Args.passes})")
    args = parser.parse_args(namespace=Args())
    for number in range(1, args.passes + 1):
        cut = one_pass()
        print(f"pass {number}: {cut} cuts")
        if cut == 0:
            return 0
    print(f"still cutting after {args.passes} passes")
    return 1


if __name__ == "__main__":
    sys.exit(main())

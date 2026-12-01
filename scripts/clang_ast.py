"""Functions and variables declared under one directory, read from libclang's AST into plain typed records."""

# libclang's Python bindings carry no types; this module is their only user and hands out typed records.
# pyright: reportMissingTypeStubs=false, reportUnknownMemberType=false, reportUnknownVariableType=false
# pyright: reportUnknownArgumentType=false, reportAny=false

from __future__ import annotations

from dataclasses import dataclass
from enum import Enum
from pathlib import Path
from typing import TYPE_CHECKING

from clang import cindex

if TYPE_CHECKING:
    from collections.abc import Iterator


class Kind(Enum):
    FUNCTION = "function"
    VARIABLE = "variable"


@dataclass(frozen=True)
class Declaration:
    kind: Kind
    mangled: str
    path: Path
    start: int
    end: int
    is_definition: bool
    # A template, a member of one, or a virtual function: its use is not visible as one symbol.
    generic: bool
    # A constexpr, consteval, defaulted or deleted function, or a constant: its uses need no symbol of its own.
    compile_time: bool


class ParseError(Exception):
    def __init__(self, source: Path, reason: str) -> None:
        super().__init__(f"{source}: {reason}")


FUNCTIONS = {
    cindex.CursorKind.FUNCTION_DECL,
    cindex.CursorKind.CXX_METHOD,
    cindex.CursorKind.CONSTRUCTOR,
    cindex.CursorKind.DESTRUCTOR,
}
TEMPLATES = {
    cindex.CursorKind.CLASS_TEMPLATE,
    cindex.CursorKind.CLASS_TEMPLATE_PARTIAL_SPECIALIZATION,
    cindex.CursorKind.FUNCTION_TEMPLATE,
}
COMPILE_TIME = {"constexpr", "consteval", "default", "delete"}
# A constant is read at compile time where it is used, so no section of it survives.
CONSTANT = {"const", "constexpr"}


def _walk(cursor: cindex.Cursor, under: str) -> Iterator[cindex.Cursor]:
    for child in cursor.get_children():
        location = child.location.file
        if location is None or not str(location.name).startswith(under):
            continue
        yield child
        if child.kind not in TEMPLATES:
            yield from _walk(child, under)


def _extent(cursor: cindex.Cursor) -> cindex.SourceRange:
    """The cursor's source range, with an `extern "C"` that wraps only it."""
    linkage = cursor.lexical_parent
    if (
        linkage is not None
        and linkage.kind == cindex.CursorKind.LINKAGE_SPEC
        and len(list(linkage.get_children())) == 1
    ):
        return linkage.extent
    return cursor.extent


def _record(cursor: cindex.Cursor) -> Declaration:
    parent = cursor.semantic_parent
    extent = _extent(cursor)
    return Declaration(
        kind=Kind.FUNCTION if cursor.kind in FUNCTIONS else Kind.VARIABLE,
        mangled=str(cursor.mangled_name),
        path=Path(str(extent.start.file.name)),
        start=int(extent.start.offset),
        end=int(extent.end.offset),
        is_definition=bool(cursor.is_definition()),
        generic=(parent is not None and parent.kind in TEMPLATES) or bool(cursor.is_virtual_method()),
        compile_time=bool(
            {str(token.spelling) for token in cursor.get_tokens()}
            & (COMPILE_TIME if cursor.kind in FUNCTIONS else CONSTANT)
        ),
    )


class Parser:
    """One libclang index, reused for every source."""

    def __init__(self) -> None:
        self._index: cindex.Index = cindex.Index.create()

    def declarations(self, source: Path, args: list[str], under: Path) -> list[Declaration]:
        """Every function and variable `source` declares under `under`, headers included; raises ParseError."""
        unit = self._index.parse(str(source), args=args)
        errors = [str(d) for d in unit.diagnostics if d.severity >= cindex.Diagnostic.Error]
        if errors:
            raise ParseError(source, errors[0])
        root = unit.cursor
        if root is None:
            raise ParseError(source, "no AST")
        return [
            _record(c) for c in _walk(root, str(under)) if c.kind in FUNCTIONS or c.kind == cindex.CursorKind.VAR_DECL
        ]

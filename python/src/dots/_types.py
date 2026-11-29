# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

"""The values of a DOTS stream, and its errors."""

from __future__ import annotations

import enum
from dataclasses import dataclass, field
from typing import NamedTuple

MAX_VALUE = 2**64 - 1
"""The largest value a stream allows."""


class Code(enum.IntEnum):
    """The codes of Section 8 of dots-binary.md."""

    OK = 0
    UNSUPPORTED_VERSION = 1
    INVALID_VALUE = 2
    UNEXPECTED_TEXT = 3
    OUTSIDE_GRID = 4
    TRUNCATED = 5
    MALFORMED = 6
    TOO_LARGE = 7
    INVALID_TEXT = 8


class Error(Exception):
    """A stream, header or frame that breaks a requirement of the spec.

    ``offset`` is the octet in the stream for reading, the number of octets
    written so far for a :class:`Writer`, and 0 for a :class:`Composer`.
    """

    def __init__(self, code: Code, offset: int) -> None:
        super().__init__(code, offset)
        self.code = code
        self.offset = offset

    def __str__(self) -> str:
        return f"{self.code.name} at offset {self.offset}"


class Version(NamedTuple):
    major: int
    minor: int
    update: int


class Position(NamedTuple):
    """A cell: column ``x`` and row ``y``, each from 0."""

    x: int
    y: int


@dataclass(frozen=True, slots=True, kw_only=True)
class Header:
    columns: int
    rows: int
    frame_rate: int
    contains_text: bool = False
    version: Version = Version(0, 2, 0)


@dataclass(frozen=True, slots=True)
class BlockRun:
    """Blocks from ``position`` rightwards, one octet each."""

    position: Position
    blocks: bytes


@dataclass(frozen=True, slots=True)
class TextRun:
    """Characters from ``position`` rightwards, one cell each; U+0000 erases."""

    position: Position
    text: str


@dataclass(frozen=True, slots=True)
class Frame:
    """A frame as it is in the stream: layered and sparse."""

    clear: bool = False
    blocks: list[BlockRun] = field(default_factory=list)
    texts: list[TextRun] = field(default_factory=list)


class Cell(NamedTuple):
    """The state of a cell: its character, if any, and its block."""

    character: str | None
    block: int

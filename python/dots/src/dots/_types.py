# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

"""The values of a DOTS stream, and its errors."""

from __future__ import annotations

import enum
from dataclasses import dataclass
from typing import NamedTuple, TypeAlias

MAX_VALUE = 2**64 - 1
"""The largest value a stream allows."""


class Code(enum.IntEnum):
    """The codes of Section 8 of dots/binary.md."""

    OK = 0
    UNSUPPORTED_VERSION = 1
    INVALID_VALUE = 2
    OUTSIDE_GRID = 3
    TRUNCATED = 4
    MALFORMED = 5
    TOO_LARGE = 6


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
    version: Version = Version(0, 3, 0)


@dataclass(frozen=True, slots=True)
class Run:
    """Blocks from ``position`` rightwards, one octet each."""

    position: Position
    blocks: bytes


@dataclass(frozen=True, slots=True)
class Clear:
    """A clear: the frame it begins starts from the initial state."""


@dataclass(frozen=True, slots=True)
class EndOfFrame:
    """The end of a frame."""


Event: TypeAlias = Clear | Run | EndOfFrame
"""A part of a frame, in stream order: a clear, if the frame has one, then
each run, then the end of the frame."""

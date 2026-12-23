# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

"""Checks of headers and runs built by callers, for writing and composing."""

from __future__ import annotations

from ._types import MAX_VALUE, BlockRun, Code, Error, Header, Position, TextRun


def _value(value: int, offset: int) -> None:
    if value < 0:
        raise Error(Code.INVALID_VALUE, offset)
    if value > MAX_VALUE:
        raise Error(Code.TOO_LARGE, offset)


def check_header(header: Header, offset: int) -> None:
    for value in (*header.version, header.columns, header.rows, header.frame_rate):
        _value(value, offset)
    if header.version[:2] != (0, 3):
        raise Error(Code.UNSUPPORTED_VERSION, offset)
    if header.columns < 1 or header.rows < 1:
        raise Error(Code.INVALID_VALUE, offset)
    if header.columns * header.rows > MAX_VALUE:
        raise Error(Code.TOO_LARGE, offset)


def _cells(header: Header, position: Position, cells: int, offset: int) -> None:
    x, y = position

    _value(x, offset)
    _value(y, offset)
    if x >= header.columns or y >= header.rows:
        raise Error(Code.OUTSIDE_GRID, offset)
    if cells > header.columns - x:
        raise Error(Code.OUTSIDE_GRID, offset)


def check_blocks(header: Header, run: BlockRun, offset: int) -> None:
    _cells(header, run.position, len(run.blocks), offset)


def check_text(header: Header, run: TextRun, offset: int) -> bytes:
    """Checks a text run, and gives its text in UTF-8."""
    try:
        data = run.text.encode("utf-8")
    except UnicodeEncodeError:  # a lone surrogate
        raise Error(Code.INVALID_TEXT, offset) from None
    _cells(header, run.position, len(run.text), offset)
    return data

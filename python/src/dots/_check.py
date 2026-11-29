# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

"""Checks of headers and frames built by callers, for writing and composing."""

from __future__ import annotations

from ._types import MAX_VALUE, Code, Error, Frame, Header, Position


def _value(value: int, offset: int) -> None:
    if value < 0:
        raise Error(Code.INVALID_VALUE, offset)
    if value > MAX_VALUE:
        raise Error(Code.TOO_LARGE, offset)


def check_header(header: Header, offset: int) -> None:
    for value in (*header.version, header.columns, header.rows, header.frame_rate):
        _value(value, offset)
    if header.version[:2] != (0, 2):
        raise Error(Code.UNSUPPORTED_VERSION, offset)
    if header.columns < 1 or header.rows < 1:
        raise Error(Code.INVALID_VALUE, offset)
    if header.columns * header.rows > MAX_VALUE:
        raise Error(Code.TOO_LARGE, offset)


def _run(header: Header, position: Position, cells: int, offset: int) -> None:
    x, y = position

    _value(x, offset)
    _value(y, offset)
    if x >= header.columns or y >= header.rows:
        raise Error(Code.OUTSIDE_GRID, offset)
    if cells > header.columns - x:
        raise Error(Code.OUTSIDE_GRID, offset)


def check_frame(header: Header, frame: Frame, offset: int) -> None:
    for run in frame.blocks:
        _run(header, run.position, len(run.blocks), offset)
    if frame.texts and not header.contains_text:
        raise Error(Code.UNEXPECTED_TEXT, offset)
    for run in frame.texts:
        try:
            run.text.encode("utf-8")
        except UnicodeEncodeError:  # a lone surrogate
            raise Error(Code.INVALID_TEXT, offset) from None
        _run(header, run.position, len(run.text), offset)

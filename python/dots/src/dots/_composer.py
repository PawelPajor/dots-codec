# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

"""Composition: frames applied to the state of the grid."""

from __future__ import annotations

from typing import Iterator

from ._check import check_frame, check_header
from ._types import Frame, Header


class Composer:
    """The state of the grid (Section 6 of dots/content.md).

    ``apply(frame)`` checks the frame, which callers may build themselves:
    a refusal raises :class:`Error`, with offset 0, and keeps the state.
    The block of a cell is read as ``grid[x, y]``.
    """

    def __init__(self, header: Header) -> None:
        check_header(header, 0)
        self.header = header
        self._blocks = bytearray(header.columns * header.rows)

    def apply(self, frame: Frame) -> None:
        check_frame(self.header, frame, 0)
        if frame.clear:
            self._blocks[:] = bytes(len(self._blocks))
        for run in frame.runs:
            start = self._index(*run.position)
            self._blocks[start : start + len(run.blocks)] = run.blocks

    def __getitem__(self, position: tuple[int, int]) -> int:
        x, y = position

        if not (0 <= x < self.header.columns and 0 <= y < self.header.rows):
            raise IndexError(f"cell {position} outside the grid")
        return self._blocks[self._index(x, y)]

    def rows(self) -> Iterator[bytes]:
        columns = self.header.columns

        for start in range(0, len(self._blocks), columns):
            yield bytes(self._blocks[start : start + columns])

    def _index(self, x: int, y: int) -> int:
        return y * self.header.columns + x

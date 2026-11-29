# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

"""Composition: frames applied to the state of the grid."""

from __future__ import annotations

from typing import Iterator

from ._check import check_frame, check_header
from ._types import Cell, Frame, Header

_ERASER = "\0"


class Composer:
    """The state of the grid (Section 6 of dots-content.md).

    ``apply(frame)`` checks the frame, which callers may build themselves:
    a refusal raises :class:`Error`, with offset 0, and keeps the state.
    A cell is read as ``grid[x, y]``.
    """

    def __init__(self, header: Header) -> None:
        check_header(header, 0)
        self.header = header
        self._blocks = bytearray(header.columns * header.rows)
        self._characters: dict[int, str] = {}  # most cells have none

    def apply(self, frame: Frame) -> None:
        check_frame(self.header, frame, 0)
        if frame.clear:
            self._blocks[:] = bytes(len(self._blocks))
            self._characters.clear()
        for block_run in frame.blocks:
            start = self._index(*block_run.position)
            self._blocks[start : start + len(block_run.blocks)] = block_run.blocks
        for text_run in frame.texts:
            start = self._index(*text_run.position)
            for i, character in enumerate(text_run.text):
                if character == _ERASER:
                    self._characters.pop(start + i, None)
                else:
                    self._characters[start + i] = character

    def __getitem__(self, position: tuple[int, int]) -> Cell:
        x, y = position

        if not (0 <= x < self.header.columns and 0 <= y < self.header.rows):
            raise IndexError(f"cell {position} outside the grid")

        index = self._index(x, y)

        return Cell(self._characters.get(index), self._blocks[index])

    def rows(self) -> Iterator[list[Cell]]:
        for y in range(self.header.rows):
            yield [self[x, y] for x in range(self.header.columns)]

    def _index(self, x: int, y: int) -> int:
        return y * self.header.columns + x

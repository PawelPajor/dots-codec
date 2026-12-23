# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

"""Composition: events applied to the state of the grid."""

from __future__ import annotations

from typing import Iterator

from ._check import check_blocks, check_header, check_text
from ._types import BlockRun, Cell, Clear, EndOfFrame, Event, Header, TextRun

_ERASER = "\0"


class Composer:
    """The state of the grid (Section 6 of dtan/content.md).

    ``apply(event)`` checks the run, which callers may build themselves: a
    refusal raises :class:`Error`, with offset 0, and keeps the state. At an
    :class:`EndOfFrame`, the state is the one the frame leaves.
    A cell is read as ``grid[x, y]``.
    """

    def __init__(self, header: Header) -> None:
        check_header(header, 0)
        self.header = header
        self._blocks = bytearray(header.columns * header.rows)
        self._characters: dict[int, str] = {}  # most cells have none

    def apply(self, event: Event) -> None:
        match event:
            case Clear():
                self._clear()
            case BlockRun():
                check_blocks(self.header, event, 0)
                start = self._index(*event.position)
                self._blocks[start : start + len(event.blocks)] = event.blocks
            case TextRun():
                check_text(self.header, event, 0)
                self._set_text(self._index(*event.position), event.text)
            case EndOfFrame():
                pass
            case _:
                raise TypeError(f"not an event: {event!r}")

    def _clear(self) -> None:
        size = len(self._blocks)

        self._blocks = bytearray()  # freed first: never two grids at once
        self._blocks = bytearray(size)
        self._characters.clear()

    def _set_text(self, start: int, text: str) -> None:
        for index, character in enumerate(text, start):
            if character == _ERASER:
                self._characters.pop(index, None)
            else:
                self._characters[index] = character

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

# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

"""Composition: events applied to the state of the grid."""

from __future__ import annotations

from typing import Iterator

from ._check import check_blocks, check_header
from ._types import Clear, EndOfFrame, Event, Header, Run


class Composer:
    """The state of the grid (Section 6 of dots/content.md).

    ``apply(event)`` checks the run, which callers may build themselves: a
    refusal raises :class:`Error`, with offset 0, and keeps the state. At an
    :class:`EndOfFrame`, the state is the one the frame leaves.
    The block of a cell is read as ``grid[x, y]``.
    """

    def __init__(self, header: Header) -> None:
        check_header(header, 0)
        self.header = header
        self._blocks = bytearray(header.columns * header.rows)

    def apply(self, event: Event) -> None:
        match event:
            case Clear():
                self._clear()
            case Run():
                check_blocks(self.header, event, 0)
                start = self._index(*event.position)
                self._blocks[start : start + len(event.blocks)] = event.blocks
            case EndOfFrame():
                pass
            case _:
                raise TypeError(f"not an event: {event!r}")

    def _clear(self) -> None:
        size = len(self._blocks)

        self._blocks = bytearray()  # freed first: never two grids at once
        self._blocks = bytearray(size)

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

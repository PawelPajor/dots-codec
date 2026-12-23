# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

"""Writing: a Writer on a binary file object."""

from __future__ import annotations

from types import TracebackType
from typing import BinaryIO

from ._check import check_blocks, check_header, check_text
from ._types import BlockRun, Clear, EndOfFrame, Event, Header, Position, TextRun


def _leb128(out: bytearray, value: int) -> None:
    while value > 0x7F:
        out.append(0x80 | (value & 0x7F))
        value >>= 7
    out.append(value)


def _run(out: bytearray, position: Position, data: bytes) -> None:
    out.append(0x02)
    _leb128(out, position.x)
    _leb128(out, position.y)
    _leb128(out, len(data))
    out += data


class Writer:
    """Writes a stream to a binary file object, as a context manager.

    Creating it writes the header, ``write(event)`` writes an event, and
    ``close()``, or leaving the ``with`` block normally, writes
    end-of-stream. Leaving it by an exception writes nothing more, so the
    stream stays truncated. A header or run that breaks the spec raises
    :class:`Error`, and a call out of order :class:`ValueError`: a refused
    call writes nothing, and the writer can go on. The file is not closed.
    """

    def __init__(self, file: BinaryIO, header: Header) -> None:
        check_header(header, 0)

        out = bytearray(b"dtan")

        for value in header.version:
            _leb128(out, value)
        _leb128(out, header.columns)
        _leb128(out, header.rows)
        _leb128(out, header.frame_rate)

        self.header = header
        self._file = file
        self._written = 0
        self._in_frame = False
        self._in_text = False
        self._closed = False
        self._put(out)

    def write(self, event: Event) -> None:
        """Writes an event. In a frame come a :class:`Clear`, if any, its
        block runs, its text runs, then an :class:`EndOfFrame`."""
        if self._closed:
            raise ValueError("write() after close()")

        out = bytearray()

        match event:
            case Clear():
                if self._in_frame:
                    raise ValueError("a Clear inside a frame")
                out.append(0x01)
            case BlockRun():
                if self._in_text:
                    raise ValueError("a BlockRun after a TextRun")
                check_blocks(self.header, event, self._written)
                _run(out, event.position, event.blocks)
            case TextRun():
                data = check_text(self.header, event, self._written)
                if not self._in_text:
                    out.append(0xFE)
                _run(out, event.position, data)
            case EndOfFrame():
                if not self._in_text:
                    out.append(0xFE)
                out.append(0xFD)
            case _:
                raise TypeError(f"not an event: {event!r}")
        self._put(out)
        self._in_frame = not isinstance(event, EndOfFrame)
        self._in_text = isinstance(event, TextRun)

    def close(self) -> None:
        if self._closed:
            return
        if self._in_frame:
            raise ValueError("close() inside a frame: no EndOfFrame")
        self._put(b"\xff")
        self._closed = True

    def __enter__(self) -> Writer:
        return self

    def __exit__(
        self,
        exc_type: type[BaseException] | None,
        exc: BaseException | None,
        traceback: TracebackType | None,
    ) -> None:
        if exc_type is None:
            self.close()
        else:
            self._closed = True

    def _put(self, data: bytes | bytearray) -> None:
        self._file.write(data)
        self._written += len(data)

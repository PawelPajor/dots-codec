# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

"""Writing: a Writer on a binary file object."""

from __future__ import annotations

from types import TracebackType
from typing import BinaryIO

from ._check import check_frame, check_header
from ._types import Frame, Header, Position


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

    Creating it writes the header, ``write(frame)`` writes a frame, and
    ``close()``, or leaving the ``with`` block normally, writes
    end-of-stream. Leaving it by an exception writes nothing more, so the
    stream stays truncated. A refused call raises :class:`Error` and writes
    nothing. The file is not closed.
    """

    def __init__(self, file: BinaryIO, header: Header) -> None:
        check_header(header, 0)

        out = bytearray(b"dots")

        for value in header.version:
            _leb128(out, value)
        _leb128(out, int(header.contains_text))
        _leb128(out, header.columns)
        _leb128(out, header.rows)
        _leb128(out, header.frame_rate)

        self.header = header
        self._file = file
        self._written = 0
        self._closed = False
        self._put(out)

    def write(self, frame: Frame) -> None:
        self._open()
        check_frame(self.header, frame, self._written)

        out = bytearray()

        if frame.clear:
            out.append(0x01)
        for block_run in frame.blocks:
            _run(out, block_run.position, block_run.blocks)
        out.append(0xFE)
        for text_run in frame.texts:
            _run(out, text_run.position, text_run.text.encode("utf-8"))
        out.append(0xFD)
        self._put(out)

    def close(self) -> None:
        if not self._closed:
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

    def _open(self) -> None:
        if self._closed:
            raise ValueError("write() after close()")

    def _put(self, data: bytes | bytearray) -> None:
        self._file.write(data)
        self._written += len(data)

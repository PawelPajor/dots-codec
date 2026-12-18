# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

"""Reading: a push Decoder, and a Reader on a binary file object."""

from __future__ import annotations

from collections import deque
from typing import BinaryIO, Iterator

from ._types import (
    MAX_VALUE,
    BlockRun,
    Code,
    Error,
    Frame,
    Header,
    Position,
    TextRun,
    Version,
)

_CLEAR = 0x01
_START_OF_RUN = 0x02
_END_OF_TEXT = 0xFD
_END_OF_BLOCKS = 0xFE
_END_OF_STREAM = 0xFF


class _Incomplete(Exception):
    """The input ends inside the part being read.

    Nothing changes before the buffer holds ``needed`` octets.
    """

    def __init__(self, needed: int) -> None:
        super().__init__(needed)
        self.needed = needed


class _Cursor:
    """A position in the buffer, whose first octet is at ``base`` in the stream.

    ``final`` says that the stream ends with the buffer.
    """

    __slots__ = ("buffer", "base", "at", "final")

    def __init__(self, buffer: bytearray, base: int, final: bool = False) -> None:
        self.buffer = buffer
        self.base = base
        self.at = 0
        self.final = final

    def error(self, code: Code, at: int) -> Error:
        return Error(code, self.base + at)

    def octet(self) -> int:
        if self.at >= len(self.buffer):
            raise _Incomplete(self.at + 1)
        octet = self.buffer[self.at]
        self.at += 1
        return octet

    def leb128(self) -> int:
        start = self.at
        value = 0
        shift = 0

        while True:
            octet = self.octet()
            if shift <= 63:
                value |= (octet & 0x7F) << shift
            elif octet & 0x7F:
                value = MAX_VALUE + 1
            shift += 7
            if octet < 0x80:
                break
        if octet == 0 and self.at - start > 1:
            raise self.error(Code.MALFORMED, self.at - 1)
        if value > MAX_VALUE:  # INT-2: known only once the leb128 ends
            raise self.error(Code.TOO_LARGE, start)
        return value


def _header(cursor: _Cursor) -> Header:
    for expected in b"dtan":
        if cursor.octet() != expected:
            raise cursor.error(Code.MALFORMED, cursor.at - 1)

    at = cursor.at
    major = cursor.leb128()

    if major != 0:
        raise cursor.error(Code.UNSUPPORTED_VERSION, at)

    at = cursor.at
    minor = cursor.leb128()

    if minor != 3:
        raise cursor.error(Code.UNSUPPORTED_VERSION, at)

    update = cursor.leb128()
    at = cursor.at
    columns = cursor.leb128()

    if columns < 1:
        raise cursor.error(Code.INVALID_VALUE, at)

    at = cursor.at
    rows = cursor.leb128()

    if rows < 1:
        raise cursor.error(Code.INVALID_VALUE, at)
    if columns * rows > MAX_VALUE:
        raise cursor.error(Code.TOO_LARGE, at)

    return Header(
        version=Version(major, minor, update),
        columns=columns,
        rows=rows,
        frame_rate=cursor.leb128(),
    )


def _run_head(cursor: _Cursor, header: Header) -> tuple[Position, int]:
    at = cursor.at
    x = cursor.leb128()

    if x >= header.columns:
        raise cursor.error(Code.OUTSIDE_GRID, at)

    at = cursor.at
    y = cursor.leb128()

    if y >= header.rows:
        raise cursor.error(Code.OUTSIDE_GRID, at)
    return Position(x, y), cursor.leb128()


def _blocks(cursor: _Cursor, header: Header, x: int, count: int) -> bytes:
    start = cursor.at
    room = header.columns - x

    if count > room:
        if len(cursor.buffer) > start + room:
            raise cursor.error(Code.OUTSIDE_GRID, start + room)
        raise _Incomplete(start + room + 1)

    end = start + count

    if len(cursor.buffer) < end:
        raise _Incomplete(end)
    cursor.at = end
    return bytes(cursor.buffer[start:end])


# The range of the second octet of a UTF-8 sequence, by its first (RFC 3629,
# Section 4), and the number of octets after the first.
def _utf8_lead(octet: int) -> tuple[int, int, int] | None:
    if octet < 0x80:
        return 0, 0, 0
    if 0xC2 <= octet <= 0xDF:
        return 1, 0x80, 0xBF
    if octet == 0xE0:
        return 2, 0xA0, 0xBF
    if 0xE1 <= octet <= 0xEC or 0xEE <= octet <= 0xEF:
        return 2, 0x80, 0xBF
    if octet == 0xED:
        return 2, 0x80, 0x9F
    if octet == 0xF0:
        return 3, 0x90, 0xBF
    if 0xF1 <= octet <= 0xF3:
        return 3, 0x80, 0xBF
    if octet == 0xF4:
        return 3, 0x80, 0x8F
    return None


def _text(cursor: _Cursor, header: Header, x: int, count: int) -> str:
    start = cursor.at
    end = start + count
    room = header.columns - x
    characters = 0

    while cursor.at < end:
        at = cursor.at
        lead = _utf8_lead(cursor.octet())

        if lead is None:
            raise cursor.error(Code.INVALID_TEXT, at)

        following, low, high = lead

        for _ in range(following):
            if cursor.at >= end:  # the data ends inside the sequence
                raise cursor.error(Code.INVALID_TEXT, at)
            if cursor.final and cursor.at >= len(cursor.buffer):  # ERR-5
                raise cursor.error(Code.INVALID_TEXT, at)
            if not low <= cursor.octet() <= high:
                raise cursor.error(Code.INVALID_TEXT, at)
            low, high = 0x80, 0xBF
        if characters >= room:
            raise cursor.error(Code.OUTSIDE_GRID, at)
        characters += 1
    return bytes(cursor.buffer[start:end]).decode("utf-8")


def _frame(cursor: _Cursor, header: Header) -> Frame | None:
    token = cursor.octet()

    if token == _END_OF_STREAM:
        return None

    clear = token == _CLEAR

    if clear:
        token = cursor.octet()

    blocks = []

    while token == _START_OF_RUN:
        position, count = _run_head(cursor, header)
        blocks.append(BlockRun(position, _blocks(cursor, header, position.x, count)))
        token = cursor.octet()
    if token != _END_OF_BLOCKS:
        raise cursor.error(Code.MALFORMED, cursor.at - 1)

    texts = []
    token = cursor.octet()

    while token == _START_OF_RUN:
        position, count = _run_head(cursor, header)
        texts.append(TextRun(position, _text(cursor, header, position.x, count)))
        token = cursor.octet()
    if token != _END_OF_TEXT:
        raise cursor.error(Code.MALFORMED, cursor.at - 1)
    return Frame(clear, blocks, texts)


class Decoder:
    """Reads a stream that arrives in pieces.

    ``feed(data)`` returns the frames completed so far. An error comes only
    after the frames before it: if a piece completes frames and then breaks
    the stream, ``feed`` returns the frames and the next call raises.
    ``close()`` raises ``TRUNCATED`` if the stream has not ended.
    """

    def __init__(self) -> None:
        self.header: Header | None = None
        self._buffer = bytearray()
        self._base = 0  # the offset of the buffer in the stream
        self._needed = 1  # the buffer length worth another attempt
        self._ended = False
        self._closed = False
        self._error: Error | None = None

    def feed(self, data: bytes) -> list[Frame]:
        if self._closed:
            raise ValueError("feed() after close()")
        if self._error is not None:
            raise self._error
        if self._ended:  # STR-2
            return []
        self._buffer += data

        frames: list[Frame] = []

        try:
            self._parse(frames)
        except Error as error:
            self._error = error
            if not frames:
                raise
        return frames

    def close(self) -> None:
        self._closed = True
        if self._error is None and not self._ended:
            self._error = self._cut_short()
        if self._error is not None:
            raise self._error

    def _cut_short(self) -> Error:
        """The error of a stream that ends with the buffer: TRUNCATED, unless
        the octets the buffer holds break it first (ERR-5)."""
        if self.header is not None:
            try:
                _frame(_Cursor(self._buffer, self._base, final=True), self.header)
            except Error as error:
                return error
            except _Incomplete:
                pass
        return Error(Code.TRUNCATED, self._base + len(self._buffer))

    def _parse(self, frames: list[Frame]) -> None:
        while not self._ended and len(self._buffer) >= self._needed:
            cursor = _Cursor(self._buffer, self._base)

            try:
                if self.header is None:
                    self.header = _header(cursor)
                else:
                    frame = _frame(cursor, self.header)
                    if frame is None:
                        self._ended = True
                    else:
                        frames.append(frame)
            except _Incomplete as incomplete:
                self._needed = incomplete.needed
                return
            del self._buffer[: cursor.at]
            self._base += cursor.at
            self._needed = 1
        if self._ended:
            self._buffer.clear()


class Reader:
    """Reads a stream from a binary file object, one frame at a time.

    Creating it reads the header, ``header``. Iterating gives the frames,
    and raises :class:`Error` where the stream breaks.
    """

    def __init__(self, file: BinaryIO, chunk_size: int = 65536) -> None:
        self._read = getattr(file, "read1", file.read)
        self._chunk_size = chunk_size
        self._decoder = Decoder()
        self._frames: deque[Frame] = deque()

        while self._decoder.header is None:
            self._more()
        self.header: Header = self._decoder.header

    def __iter__(self) -> Iterator[Frame]:
        return self

    def __next__(self) -> Frame:
        while not self._frames:
            if self._decoder._ended:
                raise StopIteration
            self._more()
        return self._frames.popleft()

    def _more(self) -> None:
        data = self._read(self._chunk_size)

        if data:
            self._frames.extend(self._decoder.feed(data))
        else:
            self._decoder.close()

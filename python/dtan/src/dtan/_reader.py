# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

"""Reading: a push Decoder, and a Reader on a binary file object."""

from __future__ import annotations

import codecs
from typing import BinaryIO, Generator, Iterator

from ._types import (
    MAX_VALUE,
    BlockRun,
    Clear,
    Code,
    EndOfFrame,
    Error,
    Event,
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


class Decoder:
    """Reads a stream that arrives in pieces.

    ``feed(piece)`` gives the events the piece completes, one at a time: the
    decoder holds the piece and one run at most, never a frame. An error
    comes where the stream breaks, after the events before it, and again at
    every later call. ``header`` is the header, once fed. ``close()`` raises
    ``TRUNCATED`` if the stream has not ended.
    """

    def __init__(self) -> None:
        self.header: Header | None = None
        self._piece = b""
        self._at = 0  # the next octet of the piece
        self._base = 0  # the offset of the piece in the stream
        self._utf8 = codecs.getincrementaldecoder("utf-8")()
        self._parser = self._parse()
        self._ended = False
        self._closed = False
        self._error: Error | None = None

    def feed(self, piece: bytes) -> Iterator[Event]:
        """Takes the next piece of the stream, and gives its events.

        They are read as they are taken. Those left when the next piece
        comes are given with the events of that piece.
        """
        if self._closed:
            raise ValueError("feed() after close()")
        if self._error is not None:
            raise self._error
        if not self._ended:  # STR-2
            self._base += self._at
            self._piece = self._piece[self._at :] + bytes(piece)
            self._at = 0
            if self.header is None:
                self._next()  # reads the header, no further
        return iter(self._next, None)

    def close(self) -> None:
        """Ends the input. Events not taken are dropped."""
        self._closed = True
        while self._next() is not None:
            pass
        if not self._ended:
            self._error = self._cut_short()
            raise self._error

    def _cut_short(self) -> Error:
        pending = len(self._utf8.getstate()[0])

        if pending:  # a text run cut inside a sequence (ERR-5)
            return Error(Code.INVALID_TEXT, self._offset - pending)
        return Error(Code.TRUNCATED, self._offset)

    def _next(self) -> Event | None:
        """The next event, or None if the piece ends before it."""
        if self._error is not None:
            raise self._error
        try:
            return next(self._parser, None)
        except Error as error:
            self._error = error
            raise

    @property
    def _offset(self) -> int:
        """The offset in the stream of the next octet."""
        return self._base + self._at

    # The parser: generators that give None each time the piece runs out, and
    # go on from there with the next one.

    def _parse(self) -> Generator[Event | None, None, None]:
        self.header = yield from self._read_header()
        yield None  # for feed: the header is read
        while (token := (yield from self._octet())) != _END_OF_STREAM:
            if token == _CLEAR:
                yield Clear()
                token = yield from self._octet()
            while token == _START_OF_RUN:
                position, count = yield from self._run_head(self.header)
                room = self.header.columns - position.x
                yield BlockRun(position, (yield from self._blocks(count, room)))
                token = yield from self._octet()
            if token != _END_OF_BLOCKS:
                raise Error(Code.MALFORMED, self._offset - 1)
            token = yield from self._octet()
            while token == _START_OF_RUN:
                position, count = yield from self._run_head(self.header)
                room = self.header.columns - position.x
                yield TextRun(position, (yield from self._text(count, room)))
                token = yield from self._octet()
            if token != _END_OF_TEXT:
                raise Error(Code.MALFORMED, self._offset - 1)
            yield EndOfFrame()
        self._ended = True
        self._piece = b""
        self._at = 0

    def _octet(self) -> Generator[None, None, int]:
        while self._at == len(self._piece):
            yield None
        octet = self._piece[self._at]
        self._at += 1
        return octet

    def _leb128(self) -> Generator[None, None, tuple[int, int]]:
        """A leb128: its value and its offset."""
        start = self._offset
        value = 0
        shift = 0

        while True:
            octet = yield from self._octet()
            if shift <= 63:
                value |= (octet & 0x7F) << shift
            elif octet & 0x7F:
                value = MAX_VALUE + 1
            shift += 7
            if octet < 0x80:
                break
        if octet == 0 and shift > 7:
            raise Error(Code.MALFORMED, self._offset - 1)
        if value > MAX_VALUE:  # INT-2: known only once the leb128 ends
            raise Error(Code.TOO_LARGE, start)
        return value, start

    def _read_header(self) -> Generator[None, None, Header]:
        for expected in b"dtan":
            if (yield from self._octet()) != expected:
                raise Error(Code.MALFORMED, self._offset - 1)

        major, at = yield from self._leb128()

        if major != 0:
            raise Error(Code.UNSUPPORTED_VERSION, at)

        minor, at = yield from self._leb128()

        if minor != 3:
            raise Error(Code.UNSUPPORTED_VERSION, at)

        update, _ = yield from self._leb128()
        columns, at = yield from self._leb128()

        if columns < 1:
            raise Error(Code.INVALID_VALUE, at)

        rows, at = yield from self._leb128()

        if rows < 1:
            raise Error(Code.INVALID_VALUE, at)
        if columns * rows > MAX_VALUE:
            raise Error(Code.TOO_LARGE, at)

        frame_rate, _ = yield from self._leb128()

        return Header(
            version=Version(major, minor, update),
            columns=columns,
            rows=rows,
            frame_rate=frame_rate,
        )

    def _run_head(self, header: Header) -> Generator[None, None, tuple[Position, int]]:
        x, at = yield from self._leb128()

        if x >= header.columns:
            raise Error(Code.OUTSIDE_GRID, at)

        y, at = yield from self._leb128()

        if y >= header.rows:
            raise Error(Code.OUTSIDE_GRID, at)

        count, _ = yield from self._leb128()

        return Position(x, y), count

    def _data(self, count: int) -> Generator[None, None, bytes]:
        """The data the piece holds, from 1 to ``count`` octets."""
        while self._at == len(self._piece):
            yield None
        data = self._piece[self._at : self._at + count]
        self._at += len(data)
        return data

    def _blocks(self, count: int, room: int) -> Generator[None, None, bytes]:
        parts = []
        left = min(count, room)

        while left > 0:
            parts.append((yield from self._data(left)))
            left -= len(parts[-1])
        if count > room:
            yield from self._octet()
            raise Error(Code.OUTSIDE_GRID, self._offset - 1)
        return b"".join(parts)

    def _text(self, count: int, room: int) -> Generator[None, None, str]:
        parts = []

        while count > 0:
            data = yield from self._data(count)
            count -= len(data)
            # Where the text starts: a sequence may have begun in earlier data.
            start = self._offset - len(data) - len(self._utf8.getstate()[0])
            invalid = None
            try:
                text = self._utf8.decode(data, final=count == 0)
            except UnicodeDecodeError as error:
                invalid = Error(Code.INVALID_TEXT, start + error.start)
                text = error.object[: error.start].decode("utf-8")
            if len(text) > room:
                raise Error(Code.OUTSIDE_GRID, start + len(text[:room].encode("utf-8")))
            if invalid is not None:
                raise invalid
            room -= len(text)
            parts.append(text)
        return "".join(parts)


class Reader:
    """Reads a stream from a binary file object, one event at a time.

    Creating it reads the header, ``header``. Iterating gives the events,
    and raises :class:`Error` where the stream breaks.
    """

    def __init__(self, file: BinaryIO, chunk_size: int = 65536) -> None:
        self._read = getattr(file, "read1", file.read)
        self._chunk_size = chunk_size
        self._decoder = Decoder()

        while self._decoder.header is None:
            self._more()
        self.header: Header = self._decoder.header

    def __iter__(self) -> Iterator[Event]:
        return self

    def __next__(self) -> Event:
        while (event := self._decoder._next()) is None:
            if self._decoder._ended:
                raise StopIteration
            self._more()
        return event

    def _more(self) -> None:
        piece = self._read(self._chunk_size)

        if piece:
            self._decoder.feed(piece)
        else:
            self._decoder.close()

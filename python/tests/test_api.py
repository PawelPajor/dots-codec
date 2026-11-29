# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

"""The behaviour of the API beyond what the spec's cases show."""

from __future__ import annotations

import io

import pytest

import dots

HEADER = dots.Header(columns=16, rows=4, frame_rate=10, contains_text=True)
HI = dots.Frame(texts=[dots.TextRun(dots.Position(0, 0), "Hi")])


def written(*frames: dots.Frame, header: dots.Header = HEADER) -> bytes:
    out = io.BytesIO()

    with dots.Writer(out, header) as writer:
        for frame in frames:
            writer.write(frame)
    return out.getvalue()


def test_round_trip() -> None:
    frame = dots.Frame(
        clear=True,
        blocks=[dots.BlockRun(dots.Position(1, 2), b"\x39\xff")],
        texts=[dots.TextRun(dots.Position(13, 0), "$0€")],
    )
    reader = dots.Reader(io.BytesIO(written(HI, frame)))

    assert reader.header == HEADER
    assert list(reader) == [HI, frame]


def test_writer_refusal_writes_nothing() -> None:
    out = io.BytesIO()

    with dots.Writer(out, HEADER) as writer:
        length = len(out.getvalue())
        with pytest.raises(dots.Error) as caught:
            writer.write(dots.Frame(texts=[dots.TextRun(dots.Position(15, 0), "Hi")]))
        assert (caught.value.code, caught.value.offset) == (dots.Code.OUTSIDE_GRID, length)
        assert len(out.getvalue()) == length


@pytest.mark.parametrize(
    "frame, code",
    [
        (dots.Frame(blocks=[dots.BlockRun(dots.Position(0, 4), b"")]), dots.Code.OUTSIDE_GRID),
        (dots.Frame(texts=[dots.TextRun(dots.Position(0, 0), "\ud800")]), dots.Code.INVALID_TEXT),
    ],
)
def test_writer_refuses(frame: dots.Frame, code: dots.Code) -> None:
    with pytest.raises(dots.Error) as caught:
        written(frame)
    assert caught.value.code == code


def test_writer_refuses_text_without_flag() -> None:
    with pytest.raises(dots.Error) as caught:
        written(HI, header=dots.Header(columns=16, rows=4, frame_rate=10))
    assert caught.value.code == dots.Code.UNEXPECTED_TEXT


@pytest.mark.parametrize(
    "header, code",
    [
        (dots.Header(columns=0, rows=4, frame_rate=0), dots.Code.INVALID_VALUE),
        (dots.Header(columns=2**32, rows=2**32, frame_rate=0), dots.Code.TOO_LARGE),
        (
            dots.Header(columns=1, rows=1, frame_rate=0, version=dots.Version(0, 3, 0)),
            dots.Code.UNSUPPORTED_VERSION,
        ),
    ],
)
def test_writer_refuses_header(header: dots.Header, code: dots.Code) -> None:
    out = io.BytesIO()

    with pytest.raises(dots.Error) as caught:
        dots.Writer(out, header)
    assert (caught.value.code, caught.value.offset) == (code, 0)
    assert out.getvalue() == b""


def test_writer_exit_by_exception_leaves_stream_truncated() -> None:
    out = io.BytesIO()

    with pytest.raises(RuntimeError):
        with dots.Writer(out, HEADER) as writer:
            writer.write(HI)
            raise RuntimeError

    decoder = dots.Decoder()

    assert decoder.feed(out.getvalue()) == [HI]
    with pytest.raises(dots.Error) as caught:
        decoder.close()
    assert (caught.value.code, caught.value.offset) == (dots.Code.TRUNCATED, len(out.getvalue()))


def test_writer_after_close() -> None:
    out = io.BytesIO()
    writer = dots.Writer(out, HEADER)

    writer.close()
    stream = out.getvalue()
    writer.close()
    assert out.getvalue() == stream
    with pytest.raises(ValueError):
        writer.write(HI)


def test_decoder_hands_over_frames_before_error() -> None:
    data = written(HI)[:-1] + b"\x00"  # the end-of-stream replaced
    decoder = dots.Decoder()

    assert decoder.feed(data) == [HI]
    with pytest.raises(dots.Error) as caught:
        decoder.close()
    assert (caught.value.code, caught.value.offset) == (dots.Code.MALFORMED, len(data) - 1)


def test_decoder_ignores_octets_after_end() -> None:
    decoder = dots.Decoder()

    assert decoder.feed(written(HI) + b"\x00garbage") == [HI]
    assert decoder.feed(b"more") == []
    decoder.close()


def test_composer() -> None:
    grid = dots.Composer(HEADER)

    grid.apply(dots.Frame(blocks=[dots.BlockRun(dots.Position(3, 0), b"\xff")]))
    grid.apply(dots.Frame(texts=[dots.TextRun(dots.Position(3, 0), "A")]))
    assert grid[3, 0] == dots.Cell("A", 0xFF)
    grid.apply(dots.Frame(texts=[dots.TextRun(dots.Position(3, 0), "\0")]))
    assert grid[3, 0] == dots.Cell(None, 0xFF)
    grid.apply(dots.Frame(clear=True))
    assert grid[3, 0] == dots.Cell(None, 0)
    assert len(list(grid.rows())) == 4


def test_composer_refusal_keeps_state() -> None:
    grid = dots.Composer(HEADER)

    grid.apply(HI)
    with pytest.raises(dots.Error) as caught:
        grid.apply(
            dots.Frame(
                clear=True,
                blocks=[dots.BlockRun(dots.Position(0, 0), b"\xff" * 17)],
            )
        )
    assert (caught.value.code, caught.value.offset) == (dots.Code.OUTSIDE_GRID, 0)
    assert grid[0, 0] == dots.Cell("H", 0)


def test_composer_index_outside() -> None:
    with pytest.raises(IndexError):
        dots.Composer(HEADER)[16, 0]

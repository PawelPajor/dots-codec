# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

"""The behaviour of the API beyond what the spec's cases show."""

from __future__ import annotations

import io

import pytest

import dtan

HEADER = dtan.Header(columns=16, rows=4, frame_rate=10)
HI = dtan.Frame(texts=[dtan.TextRun(dtan.Position(0, 0), "Hi")])


def written(*frames: dtan.Frame, header: dtan.Header = HEADER) -> bytes:
    out = io.BytesIO()

    with dtan.Writer(out, header) as writer:
        for frame in frames:
            writer.write(frame)
    return out.getvalue()


def test_round_trip() -> None:
    frame = dtan.Frame(
        clear=True,
        blocks=[dtan.BlockRun(dtan.Position(1, 2), b"\x39\xff")],
        texts=[dtan.TextRun(dtan.Position(13, 0), "$0€")],
    )
    reader = dtan.Reader(io.BytesIO(written(HI, frame)))

    assert reader.header == HEADER
    assert list(reader) == [HI, frame]


def test_writer_refusal_writes_nothing() -> None:
    out = io.BytesIO()

    with dtan.Writer(out, HEADER) as writer:
        length = len(out.getvalue())
        with pytest.raises(dtan.Error) as caught:
            writer.write(dtan.Frame(texts=[dtan.TextRun(dtan.Position(15, 0), "Hi")]))
        assert (caught.value.code, caught.value.offset) == (dtan.Code.OUTSIDE_GRID, length)
        assert len(out.getvalue()) == length


@pytest.mark.parametrize(
    "frame, code",
    [
        (dtan.Frame(blocks=[dtan.BlockRun(dtan.Position(0, 4), b"")]), dtan.Code.OUTSIDE_GRID),
        (dtan.Frame(texts=[dtan.TextRun(dtan.Position(0, 0), "\ud800")]), dtan.Code.INVALID_TEXT),
    ],
)
def test_writer_refuses(frame: dtan.Frame, code: dtan.Code) -> None:
    with pytest.raises(dtan.Error) as caught:
        written(frame)
    assert caught.value.code == code


@pytest.mark.parametrize(
    "header, code",
    [
        (dtan.Header(columns=0, rows=4, frame_rate=0), dtan.Code.INVALID_VALUE),
        (dtan.Header(columns=2**32, rows=2**32, frame_rate=0), dtan.Code.TOO_LARGE),
        (
            dtan.Header(columns=1, rows=1, frame_rate=0, version=dtan.Version(0, 2, 0)),
            dtan.Code.UNSUPPORTED_VERSION,
        ),
    ],
)
def test_writer_refuses_header(header: dtan.Header, code: dtan.Code) -> None:
    out = io.BytesIO()

    with pytest.raises(dtan.Error) as caught:
        dtan.Writer(out, header)
    assert (caught.value.code, caught.value.offset) == (code, 0)
    assert out.getvalue() == b""


def test_writer_exit_by_exception_leaves_stream_truncated() -> None:
    out = io.BytesIO()

    with pytest.raises(RuntimeError):
        with dtan.Writer(out, HEADER) as writer:
            writer.write(HI)
            raise RuntimeError

    decoder = dtan.Decoder()

    assert decoder.feed(out.getvalue()) == [HI]
    with pytest.raises(dtan.Error) as caught:
        decoder.close()
    assert (caught.value.code, caught.value.offset) == (dtan.Code.TRUNCATED, len(out.getvalue()))


def test_writer_after_close() -> None:
    out = io.BytesIO()
    writer = dtan.Writer(out, HEADER)

    writer.close()
    stream = out.getvalue()
    writer.close()
    assert out.getvalue() == stream
    with pytest.raises(ValueError):
        writer.write(HI)


def test_decoder_hands_over_frames_before_error() -> None:
    data = written(HI)[:-1] + b"\x00"  # the end-of-stream replaced
    decoder = dtan.Decoder()

    assert decoder.feed(data) == [HI]
    with pytest.raises(dtan.Error) as caught:
        decoder.close()
    assert (caught.value.code, caught.value.offset) == (dtan.Code.MALFORMED, len(data) - 1)


def test_decoder_ignores_octets_after_end() -> None:
    decoder = dtan.Decoder()

    assert decoder.feed(written(HI) + b"\x00garbage") == [HI]
    assert decoder.feed(b"more") == []
    decoder.close()


def test_composer() -> None:
    grid = dtan.Composer(HEADER)

    grid.apply(dtan.Frame(blocks=[dtan.BlockRun(dtan.Position(3, 0), b"\xff")]))
    grid.apply(dtan.Frame(texts=[dtan.TextRun(dtan.Position(3, 0), "A")]))
    assert grid[3, 0] == dtan.Cell("A", 0xFF)
    grid.apply(dtan.Frame(texts=[dtan.TextRun(dtan.Position(3, 0), "\0")]))
    assert grid[3, 0] == dtan.Cell(None, 0xFF)
    grid.apply(dtan.Frame(clear=True))
    assert grid[3, 0] == dtan.Cell(None, 0)
    assert len(list(grid.rows())) == 4


def test_composer_refusal_keeps_state() -> None:
    grid = dtan.Composer(HEADER)

    grid.apply(HI)
    with pytest.raises(dtan.Error) as caught:
        grid.apply(
            dtan.Frame(
                clear=True,
                blocks=[dtan.BlockRun(dtan.Position(0, 0), b"\xff" * 17)],
            )
        )
    assert (caught.value.code, caught.value.offset) == (dtan.Code.OUTSIDE_GRID, 0)
    assert grid[0, 0] == dtan.Cell("H", 0)


def test_composer_index_outside() -> None:
    with pytest.raises(IndexError):
        dtan.Composer(HEADER)[16, 0]

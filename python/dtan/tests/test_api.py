# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

"""The behaviour of the API beyond what the spec's cases show."""

from __future__ import annotations

import io

import pytest

import dtan

HEADER = dtan.Header(columns=16, rows=4, frame_rate=10)
END = dtan.EndOfFrame()
HI = dtan.TextRun(dtan.Position(0, 0), "Hi")
WIDE = dtan.BlockRun(dtan.Position(15, 0), b"\x01\x02")  # past the end of its row


def written(*events: dtan.Event, header: dtan.Header = HEADER) -> bytes:
    out = io.BytesIO()

    with dtan.Writer(out, header) as writer:
        for event in events:
            writer.write(event)
    return out.getvalue()


def test_round_trip() -> None:
    events = [
        HI,
        END,
        dtan.Clear(),
        dtan.BlockRun(dtan.Position(1, 2), b"\x39\xff"),
        dtan.TextRun(dtan.Position(13, 0), "$0€"),
        END,
        END,  # a frame without a clear or runs
    ]
    reader = dtan.Reader(io.BytesIO(written(*events)))

    assert reader.header == HEADER
    assert list(reader) == events


def test_writer_refusal_writes_nothing() -> None:
    out = io.BytesIO()

    with dtan.Writer(out, HEADER) as writer:
        writer.write(dtan.BlockRun(dtan.Position(0, 0), b"\x07"))
        length = len(out.getvalue())
        with pytest.raises(dtan.Error) as caught:
            writer.write(WIDE)
        assert (caught.value.code, caught.value.offset) == (dtan.Code.OUTSIDE_GRID, length)
        assert len(out.getvalue()) == length
        writer.write(HI)  # the writer goes on
        writer.write(END)

    assert list(dtan.Reader(io.BytesIO(out.getvalue()))) == [
        dtan.BlockRun(dtan.Position(0, 0), b"\x07"),
        HI,
        END,
    ]


@pytest.mark.parametrize(
    "run, code",
    [
        (dtan.BlockRun(dtan.Position(0, 4), b""), dtan.Code.OUTSIDE_GRID),
        (dtan.BlockRun(dtan.Position(16, 0), b""), dtan.Code.OUTSIDE_GRID),
        (dtan.TextRun(dtan.Position(15, 0), "Hi"), dtan.Code.OUTSIDE_GRID),
        (dtan.TextRun(dtan.Position(0, 0), "\ud800"), dtan.Code.INVALID_TEXT),
    ],
)
def test_writer_refuses(run: dtan.Event, code: dtan.Code) -> None:
    with pytest.raises(dtan.Error) as caught:
        written(run)
    assert caught.value.code == code


@pytest.mark.parametrize(
    "events",
    [
        [dtan.Clear(), dtan.Clear()],
        [HI, dtan.Clear()],
        [HI, dtan.BlockRun(dtan.Position(0, 0), b"")],
        [HI],  # closed inside a frame
        [dtan.Clear()],
    ],
)
def test_writer_out_of_order(events: list[dtan.Event]) -> None:
    with pytest.raises(ValueError):
        written(*events)


def test_not_an_event() -> None:
    with pytest.raises(TypeError):
        written("Hi")
    with pytest.raises(TypeError):
        dtan.Composer(HEADER).apply("Hi")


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

    assert list(decoder.feed(out.getvalue())) == [HI]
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


def test_decoder_gives_a_run_at_its_last_octet() -> None:
    data = written(HI, HI, END)
    decoder = dtan.Decoder()
    given = [list(decoder.feed(data[i : i + 1])) for i in range(len(data))]

    # A header of 10 octets, end-of-blocks, two runs of 6, end-of-text.
    assert [i for i, events in enumerate(given, 1) if events] == [17, 23, 24]
    decoder.close()


def test_decoder_reads_the_header_when_fed() -> None:
    decoder = dtan.Decoder()

    decoder.feed(written(HI, END))
    assert decoder.header == HEADER


def test_decoder_keeps_events_not_taken() -> None:
    data = written(HI, END)
    decoder = dtan.Decoder()

    decoder.feed(data[:-3])
    assert list(decoder.feed(data[-3:])) == [HI, END]
    decoder.close()


def test_decoder_gives_events_before_error() -> None:
    data = written(HI, END)[:-1] + b"\x00"  # the end-of-stream replaced
    decoder = dtan.Decoder()
    events = decoder.feed(data)

    assert [next(events), next(events)] == [HI, END]
    for call in (lambda: next(events), lambda: decoder.feed(b""), decoder.close):
        with pytest.raises(dtan.Error) as caught:
            call()
        assert (caught.value.code, caught.value.offset) == (dtan.Code.MALFORMED, len(data) - 1)


def test_decoder_ignores_octets_after_end() -> None:
    decoder = dtan.Decoder()

    assert list(decoder.feed(written(HI, END) + b"\x00garbage")) == [HI, END]
    assert list(decoder.feed(b"more")) == []
    decoder.close()


def test_composer() -> None:
    grid = dtan.Composer(HEADER)

    grid.apply(dtan.BlockRun(dtan.Position(3, 0), b"\xff"))
    grid.apply(dtan.TextRun(dtan.Position(3, 0), "A"))
    grid.apply(END)
    assert grid[3, 0] == dtan.Cell("A", 0xFF)
    grid.apply(dtan.TextRun(dtan.Position(3, 0), "\0"))
    assert grid[3, 0] == dtan.Cell(None, 0xFF)
    grid.apply(dtan.Clear())
    assert grid[3, 0] == dtan.Cell(None, 0)
    assert len(list(grid.rows())) == 4


def test_composer_refusal_keeps_state() -> None:
    grid = dtan.Composer(HEADER)

    grid.apply(HI)
    with pytest.raises(dtan.Error) as caught:
        grid.apply(dtan.BlockRun(dtan.Position(0, 0), b"\xff" * 17))
    assert (caught.value.code, caught.value.offset) == (dtan.Code.OUTSIDE_GRID, 0)
    assert grid[0, 0] == dtan.Cell("H", 0)


def test_composer_index_outside() -> None:
    with pytest.raises(IndexError):
        dtan.Composer(HEADER)[16, 0]

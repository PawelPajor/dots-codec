# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

"""The behaviour of the API beyond what the spec's cases show."""

from __future__ import annotations

import io

import pytest

import dots

HEADER = dots.Header(columns=16, rows=4, frame_rate=10)
END = dots.EndOfFrame()
HI = dots.Run(dots.Position(0, 0), b"\x47\x39")
WIDE = dots.Run(dots.Position(15, 0), b"\x01\x02")  # past the end of its row


def written(*events: dots.Event, header: dots.Header = HEADER) -> bytes:
    out = io.BytesIO()

    with dots.Writer(out, header) as writer:
        for event in events:
            writer.write(event)
    return out.getvalue()


def test_round_trip() -> None:
    events = [
        HI,
        END,
        dots.Clear(),
        dots.Run(dots.Position(1, 2), b"\x39\xff"),
        dots.Run(dots.Position(13, 0), b"\x00\x01\xfe"),
        END,
        END,  # a frame without a clear or runs
    ]
    reader = dots.Reader(io.BytesIO(written(*events)))

    assert reader.header == HEADER
    assert list(reader) == events


def test_writer_refusal_writes_nothing() -> None:
    out = io.BytesIO()

    with dots.Writer(out, HEADER) as writer:
        writer.write(dots.Run(dots.Position(0, 0), b"\x07"))
        length = len(out.getvalue())
        with pytest.raises(dots.Error) as caught:
            writer.write(WIDE)
        assert (caught.value.code, caught.value.offset) == (dots.Code.OUTSIDE_GRID, length)
        assert len(out.getvalue()) == length
        writer.write(HI)  # the writer goes on
        writer.write(END)

    assert list(dots.Reader(io.BytesIO(out.getvalue()))) == [
        dots.Run(dots.Position(0, 0), b"\x07"),
        HI,
        END,
    ]


@pytest.mark.parametrize(
    "run, code",
    [
        (dots.Run(dots.Position(0, 4), b""), dots.Code.OUTSIDE_GRID),
        (dots.Run(dots.Position(16, 0), b""), dots.Code.OUTSIDE_GRID),
    ],
)
def test_writer_refuses(run: dots.Event, code: dots.Code) -> None:
    with pytest.raises(dots.Error) as caught:
        written(run)
    assert caught.value.code == code


@pytest.mark.parametrize(
    "events",
    [
        [dots.Clear(), dots.Clear()],
        [HI, dots.Clear()],
        [HI],  # closed inside a frame
        [dots.Clear()],
    ],
)
def test_writer_out_of_order(events: list[dots.Event]) -> None:
    with pytest.raises(ValueError):
        written(*events)


def test_not_an_event() -> None:
    with pytest.raises(TypeError):
        written("Hi")
    with pytest.raises(TypeError):
        dots.Composer(HEADER).apply("Hi")


@pytest.mark.parametrize(
    "header, code",
    [
        (dots.Header(columns=0, rows=4, frame_rate=0), dots.Code.INVALID_VALUE),
        (dots.Header(columns=2**32, rows=2**32, frame_rate=0), dots.Code.TOO_LARGE),
        (
            dots.Header(columns=1, rows=1, frame_rate=0, version=dots.Version(0, 2, 0)),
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

    assert list(decoder.feed(out.getvalue())) == [HI]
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


def test_decoder_gives_a_run_at_its_last_octet() -> None:
    data = written(HI, HI, END)
    decoder = dots.Decoder()
    given = [list(decoder.feed(data[i : i + 1])) for i in range(len(data))]

    # A header of 10 octets, two runs of 6, end-of-blocks.
    assert [i for i, events in enumerate(given, 1) if events] == [16, 22, 23]
    decoder.close()


def test_decoder_reads_the_header_when_fed() -> None:
    decoder = dots.Decoder()

    decoder.feed(written(HI, END))
    assert decoder.header == HEADER


def test_decoder_keeps_events_not_taken() -> None:
    data = written(HI, END)
    decoder = dots.Decoder()

    decoder.feed(data[:-3])
    assert list(decoder.feed(data[-3:])) == [HI, END]
    decoder.close()


def test_decoder_gives_events_before_error() -> None:
    data = written(HI, END)[:-1] + b"\x00"  # the end-of-stream replaced
    decoder = dots.Decoder()
    events = decoder.feed(data)

    assert [next(events), next(events)] == [HI, END]
    for call in (lambda: next(events), lambda: decoder.feed(b""), decoder.close):
        with pytest.raises(dots.Error) as caught:
            call()
        assert (caught.value.code, caught.value.offset) == (dots.Code.MALFORMED, len(data) - 1)


def test_decoder_ignores_octets_after_end() -> None:
    decoder = dots.Decoder()

    assert list(decoder.feed(written(HI, END) + b"\x00garbage")) == [HI, END]
    assert list(decoder.feed(b"more")) == []
    decoder.close()


def test_composer() -> None:
    grid = dots.Composer(HEADER)

    grid.apply(dots.Run(dots.Position(3, 0), b"\xff"))
    assert grid[3, 0] == 0xFF
    grid.apply(dots.Run(dots.Position(3, 0), b"\x39"))
    grid.apply(END)
    assert grid[3, 0] == 0x39
    grid.apply(dots.Clear())
    assert grid[3, 0] == 0
    assert list(grid.rows()) == [bytes(16)] * 4


def test_composer_refusal_keeps_state() -> None:
    grid = dots.Composer(HEADER)

    grid.apply(HI)
    with pytest.raises(dots.Error) as caught:
        grid.apply(dots.Run(dots.Position(0, 0), b"\xff" * 17))
    assert (caught.value.code, caught.value.offset) == (dots.Code.OUTSIDE_GRID, 0)
    assert grid[0, 0] == 0x47


def test_composer_index_outside() -> None:
    with pytest.raises(IndexError):
        dots.Composer(HEADER)[16, 0]

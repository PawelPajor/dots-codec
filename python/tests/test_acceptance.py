# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

"""Every case of the validation suite and every example of the spec.

Each stream is read whole and octet by octet. A reject case gives the code
and offset of its .meta. Any other stream is accepted, with the header of
its .meta if it has one, composed and compared with its .surface if it has
one, and written again: octet for octet the same stream, up to its
end-of-stream (STR-2).
"""

from __future__ import annotations

import io
import tomllib
from pathlib import Path

import pytest

import dots

SPEC = Path(__file__).resolve().parents[2] / "spec"
SUITE = SPEC / "validation-suite"
STREAMS = sorted(
    [*SUITE.glob("accept/*.dots"), *SUITE.glob("reject/*.dots"), *SPEC.glob("examples/*.dots")]
)


def braille(block: int) -> str:
    """The Braille pattern of a block (Section 5 of dots-content.md)."""
    added = (0x01, 0x08, 0x02, 0x10, 0x04, 0x20, 0x40, 0x80)

    return chr(0x2800 + sum(value for bit, value in enumerate(added) if block >> bit & 1))


def read_whole(data: bytes) -> tuple[dots.Header, list[dots.Frame]]:
    reader = dots.Reader(io.BytesIO(data))

    return reader.header, list(reader)


def read_octets(data: bytes) -> tuple[dots.Header, list[dots.Frame]]:
    decoder = dots.Decoder()
    frames = []

    for i in range(len(data)):
        frames += decoder.feed(data[i : i + 1])
    decoder.close()
    assert decoder.header is not None
    return decoder.header, frames


def surface(header: dots.Header, frames: list[dots.Frame]) -> str:
    grid = dots.Composer(header)
    out = []

    for frame in frames:
        grid.apply(frame)
        for row in grid.rows():
            out += [braille(c.block) if c.character is None else c.character for c in row]
    return "".join(out)


def empty_as_braille(text: str) -> str:
    return text.replace(" ", "⠀")


def test_suite_found() -> None:
    assert STREAMS, f"no streams under {SPEC}: is the spec submodule checked out?"


@pytest.mark.parametrize("path", STREAMS, ids=lambda p: f"{p.parent.name}/{p.stem}")
@pytest.mark.parametrize("read", [read_whole, read_octets])
def test_stream(path: Path, read) -> None:
    data = path.read_bytes()
    meta_path = path.with_suffix(".meta")
    meta = tomllib.loads(meta_path.read_text("utf-8")) if meta_path.exists() else {}

    if "code" in meta:
        with pytest.raises(dots.Error) as caught:
            read(data)
        assert (caught.value.code.name, caught.value.offset) == (meta["code"], meta["offset"])
        return

    header, frames = read(data)

    if "header" in meta:
        expected = meta["header"]
        version = dots.Version(*map(int, expected["dots-version"].split(".")))
        assert header == dots.Header(
            version=version,
            contains_text=expected["contains-text"],
            columns=expected["columns"],
            rows=expected["rows"],
            frame_rate=int(expected["frame-rate"]),
        )

    surface_path = path.with_suffix(".surface")

    if surface_path.exists():
        expected_surface = surface_path.read_text("utf-8")
        assert empty_as_braille(surface(header, frames)) == empty_as_braille(expected_surface)

    out = io.BytesIO()

    with dots.Writer(out, header) as writer:
        for frame in frames:
            writer.write(frame)
    assert out.getvalue() == data[: len(out.getvalue())]

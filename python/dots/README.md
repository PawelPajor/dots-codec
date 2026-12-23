<!--
SPDX-License-Identifier: MIT OR Apache-2.0
Copyright (c) 2026 Pawel Pajor
-->

# python/dots

Python port of DOTS: the package `dots-codec`, imported as `dots`,
standard library only, written from the specification. It needs Python
3.11 or later.

A stream is read and written event by event: a `Clear`, a `Run`, an
`EndOfFrame`.
No frame is ever held whole. Every failure of a stream, header or run is
a `dots.Error`, holding its `code` (a `dots.Code`) and `offset`.

## Reading

```python
with open("a.dots", "rb") as f:
    reader = dots.Reader(f)   # reads the header: reader.header
    for event in reader:
        ...
```

For input that arrives in pieces:

```python
decoder = dots.Decoder()

for piece in pieces:
    for event in decoder.feed(piece):
        ...
decoder.close()  # TRUNCATED if the stream has not ended
```

To show the frames, apply each event to a composer:

```python
grid = dots.Composer(reader.header)

grid.apply(event)  # at an EndOfFrame, the frame is complete
grid[x, y]         # the block, 0 to 255
grid.rows()        # the rows, top to bottom, as bytes
```

## Writing

```python
header = dots.Header(columns=16, rows=4, frame_rate=10)

with open("a.dots", "wb") as f, dots.Writer(f, header) as writer:
    writer.write(dots.Run(dots.Position(0, 0), b"\x39\xff"))
    writer.write(dots.EndOfFrame())
# end-of-stream is written on leaving the block, unless by an exception
```

Each run is checked when it is written: a refused one writes nothing,
and the runs before it stay written.

## Testing

From this directory:

```sh
python -m pip install .
python -m pip install --group test
python -m pytest
```

The tests run against the installed package.

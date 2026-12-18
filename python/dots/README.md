<!--
SPDX-License-Identifier: MIT OR Apache-2.0
Copyright (c) 2026 Pawel Pajor
-->

# python/dots

Python port of DOTS: the package `dots-codec`, imported as `dots`,
standard library only, written from the specification. It needs Python
3.11 or later.

The unit is a frame. Every failure of a stream, header or frame is a
`dots.Error`, holding its `code` (a `dots.Code`) and `offset`.

## Reading

```python
with open("a.dots", "rb") as f:
    reader = dots.Reader(f)   # reads the header: reader.header
    for frame in reader:
        ...
```

For input that arrives in pieces:

```python
decoder = dots.Decoder()

for piece in pieces:
    for frame in decoder.feed(piece):
        ...
decoder.close()  # TRUNCATED if the stream has not ended
```

To show the frames, apply each to a composer:

```python
grid = dots.Composer(reader.header)

grid.apply(frame)
grid[x, y]       # the block, 0 to 255
grid.rows()      # the rows, top to bottom, as bytes
```

## Writing

```python
header = dots.Header(columns=16, rows=4, frame_rate=10)

with open("a.dots", "wb") as f, dots.Writer(f, header) as writer:
    writer.write(dots.Frame(runs=[dots.Run(dots.Position(0, 0), b"\x39\xff")]))
# end-of-stream is written on leaving the block, unless by an exception
```

Each call checks its input before writing: a refused call writes
nothing.

## Testing

From this directory:

```sh
python -m pip install .
python -m pip install --group test
python -m pytest
```

The tests run against the installed package.

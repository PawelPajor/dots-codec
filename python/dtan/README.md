<!--
SPDX-License-Identifier: MIT OR Apache-2.0
Copyright (c) 2026 Pawel Pajor
-->

# python/dtan

Python port of DTAN: the package `dtan-codec`, imported as `dtan`,
standard library only, written from the specification. It needs Python
3.11 or later.

A stream is read and written event by event: a `Clear`, a
`BlockRun` or `TextRun`, an `EndOfFrame`.
No frame is ever held whole. Every failure of a stream, header or run is
a `dtan.Error`, holding its `code` (a `dtan.Code`) and `offset`.

## Reading

```python
with open("a.dtan", "rb") as f:
    reader = dtan.Reader(f)   # reads the header: reader.header
    for event in reader:
        ...
```

For input that arrives in pieces:

```python
decoder = dtan.Decoder()

for piece in pieces:
    for event in decoder.feed(piece):
        ...
decoder.close()  # TRUNCATED if the stream has not ended
```

To show the frames, apply each event to a composer:

```python
grid = dtan.Composer(reader.header)

grid.apply(event)  # at an EndOfFrame, the frame is complete
grid[x, y]         # Cell(character, block)
grid.rows()        # the rows, top to bottom
```

## Writing

```python
header = dtan.Header(columns=16, rows=4, frame_rate=10)

with open("a.dtan", "wb") as f, dtan.Writer(f, header) as writer:
    writer.write(dtan.TextRun(dtan.Position(0, 0), "Hi"))
    writer.write(dtan.EndOfFrame())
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

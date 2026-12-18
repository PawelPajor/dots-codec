<!--
SPDX-License-Identifier: MIT OR Apache-2.0
Copyright (c) 2026 Pawel Pajor
-->

# python/dtan

Python port of DTAN: the package `dtan-codec`, imported as `dtan`,
standard library only, written from the specification. It needs Python
3.11 or later.

The unit is a frame. Every failure of a stream, header or frame is a
`dtan.Error`, holding its `code` (a `dtan.Code`) and `offset`.

## Reading

```python
with open("a.dtan", "rb") as f:
    reader = dtan.Reader(f)   # reads the header: reader.header
    for frame in reader:
        ...
```

For input that arrives in pieces:

```python
decoder = dtan.Decoder()

for piece in pieces:
    for frame in decoder.feed(piece):
        ...
decoder.close()  # TRUNCATED if the stream has not ended
```

To show the frames, apply each to a composer:

```python
grid = dtan.Composer(reader.header)

grid.apply(frame)
grid[x, y]       # Cell(character, block)
grid.rows()      # the rows, top to bottom
```

## Writing

```python
header = dtan.Header(columns=16, rows=4, frame_rate=10)

with open("a.dtan", "wb") as f, dtan.Writer(f, header) as writer:
    writer.write(dtan.Frame(texts=[dtan.TextRun(dtan.Position(0, 0), "Hi")]))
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

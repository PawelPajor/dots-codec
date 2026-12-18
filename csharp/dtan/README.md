<!--
SPDX-License-Identifier: MIT OR Apache-2.0
Copyright (c) 2026 Pawel Pajor
-->

# csharp/dtan

C# port of DTAN: the NuGet package `DtanCodec`, namespace `Dtan`, for
.NET 10, base class library only, written from the specification.

A stream that is not well-formed throws a `DtanException`, holding its
`Code` (a `DtanErrorCode`) and `Offset`. A header or frame that would
make an ill-formed stream throws an `ArgumentException`, and nothing is
written.

## Reading

```csharp
using var reader = DtanReader.Open(File.OpenRead("a.dtan"));   // reads reader.Header

foreach (Frame frame in reader.ReadFrames())
{
    ...
}
```

`DtanReader.OpenAsync` and `ReadFramesAsync` do the same asynchronously.

## Writing

```csharp
var header = new Header { Columns = 16, Rows = 4, FrameRate = 10 };
using var writer = DtanWriter.Create(File.Create("a.dtan"), header);

writer.Write(new Frame(false, [new BlockRun(new Position(0, 0), [0x39])], []));
writer.Complete();   // writes end-of-stream
```

Without `Complete`, the stream is left without end-of-stream. Disposing
the reader or writer closes its stream, unless it was given
`leaveOpen: true`.

## Composing

```csharp
var composer = new Composer(reader.Header);

composer.Apply(frame);
Cell cell = composer[x, y];   // cell.Character (a Rune?) and cell.Block
```

## Tests

```sh
dotnet test
```

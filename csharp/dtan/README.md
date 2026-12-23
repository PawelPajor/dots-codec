<!--
SPDX-License-Identifier: MIT OR Apache-2.0
Copyright (c) 2026 Pawel Pajor
-->

# csharp/dtan

C# port of DTAN: the NuGet package `DtanCodec`, namespace `Dtan`, for
.NET 10, base class library only, written from the specification.

A stream that is not well-formed throws a `DtanException`, holding its
`Code` (a `DtanErrorCode`) and `Offset`. A header or run that would
make an ill-formed stream throws an `ArgumentException`, and nothing of
it is written.

A stream is read, composed and written event by event: a `Clear`, a
`BlockRun` or `TextRun`, an `EndOfFrame`. No frame is ever held whole. The reader
and writer use their `Stream` one octet at a time, and buffer nothing. A
`FileStream` has its own buffer; wrap a slow stream without one, such as
a network stream, in a `BufferedStream`.

## Reading

```csharp
using var reader = DtanReader.Open(File.OpenRead("a.dtan"));   // reads reader.Header

foreach (Event item in reader.ReadEvents())
{
    ...
}
```

`DtanReader.OpenAsync` and `ReadEventsAsync` do the same asynchronously.

## Writing

```csharp
var header = new Header { Columns = 16, Rows = 4, FrameRate = 10 };
using var writer = DtanWriter.Create(File.Create("a.dtan"), header);

writer.Write(new BlockRun(new Position(0, 0), [0x39]));
writer.Write(new EndOfFrame());
writer.Complete();   // writes end-of-stream
```

Without `Complete`, the stream is left without end-of-stream. Disposing
the reader or writer closes its stream, unless it was given
`leaveOpen: true`.

## Composing

```csharp
var composer = new Composer(reader.Header);

composer.Apply(item);          // at an EndOfFrame, the frame is complete
Cell cell = composer[x, y];   // cell.Character (a Rune?) and cell.Block
```

## Tests

```sh
dotnet test
```

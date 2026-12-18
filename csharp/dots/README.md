<!--
SPDX-License-Identifier: MIT OR Apache-2.0
Copyright (c) 2026 Pawel Pajor
-->

# csharp/dots

C# port of DOTS: the NuGet package `DotsCodec`, namespace `Dots`, for
.NET 10, base class library only, written from the specification.

A stream that is not well-formed throws a `DotsException`, holding its
`Code` (a `DotsErrorCode`) and `Offset`. A header or frame that would
make an ill-formed stream throws an `ArgumentException`, and nothing is
written.

## Reading

```csharp
using var reader = DotsReader.Open(File.OpenRead("a.dots"));   // reads reader.Header

foreach (Frame frame in reader.ReadFrames())
{
    ...
}
```

`DotsReader.OpenAsync` and `ReadFramesAsync` do the same asynchronously.

## Writing

```csharp
var header = new Header { Columns = 16, Rows = 4, FrameRate = 10 };
using var writer = DotsWriter.Create(File.Create("a.dots"), header);

writer.Write(new Frame(false, [new Run(new Position(0, 0), [0x39])]));
writer.Complete();   // writes end-of-stream
```

Without `Complete`, the stream is left without end-of-stream. Disposing
the reader or writer closes its stream, unless it was given
`leaveOpen: true`.

## Composing

```csharp
var composer = new Composer(reader.Header);

composer.Apply(frame);
byte block = composer[x, y];
```

## Tests

```sh
dotnet test
```

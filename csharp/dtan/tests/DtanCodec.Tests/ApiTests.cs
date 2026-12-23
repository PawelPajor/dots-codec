// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading.Tasks;
using Xunit;

namespace Dtan.Tests;

/// <summary>The behaviour of the API beyond the specification's cases.</summary>
public class ApiTests
{
    private static readonly Header Grid = new() { Columns = 4, Rows = 2, FrameRate = 0 };

    private static readonly EndOfFrame End = new();

    private static BlockRun Blocks(ulong x, params byte[] blocks) => new(new Position(x, 0), [.. blocks]);

    private static TextRun Text(ulong x, string text) => new(new Position(x, 0), text);

    [Fact]
    public void WriterRefusesABadRunAndGoesOn()
    {
        MemoryStream output = new();
        using DtanWriter writer = DtanWriter.Create(output, Grid);

        writer.Write(Blocks(0, 7));

        long written = output.Length;

        Assert.Throws<ArgumentException>(() => writer.Write(Blocks(3, 1, 2)));
        Assert.Throws<ArgumentException>(() => writer.Write(Text(0, "\uD800")));
        Assert.Throws<ArgumentException>(() => writer.Write(Text(4, "")));
        Assert.Throws<ArgumentNullException>(() => writer.Write(null!));
        Assert.Equal(written, output.Length);
        writer.Write(Text(3, "€"));
        writer.Write(End);
        writer.Complete();
        Assert.Equal(
            ["Blocks (0, 0): 07", "Text (3, 0): E282AC", "EndOfFrame"],
            DtanReader.Open(new MemoryStream(output.ToArray())).ReadEvents().Select(SpecTests.Show));
    }

    [Fact]
    public void WriterRefusesEventsOutOfOrder()
    {
        MemoryStream output = new();
        using DtanWriter writer = DtanWriter.Create(output, Grid);

        writer.Write(new Clear());
        writer.Write(Text(0, "A"));

        long written = output.Length;

        Assert.Throws<InvalidOperationException>(() => writer.Write(new Clear()));
        Assert.Throws<InvalidOperationException>(() => writer.Write(Blocks(0, 1)));
        Assert.Throws<InvalidOperationException>(writer.Complete);
        Assert.Equal(written, output.Length);
        writer.Write(End);
        writer.Write(new Clear());
        writer.Write(End);
        writer.Complete();
    }

    [Fact]
    public void AnEventIsWrittenAtOnce()
    {
        MemoryStream output = new();
        using DtanWriter writer = DtanWriter.Create(output, Grid);

        Assert.Equal(10, output.Length);
        writer.Write(Blocks(0, 1, 2));
        Assert.Equal(16, output.Length);
        writer.Write(End);
        Assert.Equal(18, output.Length);
    }

    [Fact]
    public async Task TheReaderTakesNoOctetAhead()
    {
        // A header of 10 octets, a run of 6, the end of the frame, end-of-stream, and more.
        byte[] stream = [.. "dtan"u8, 0, 3, 0, 4, 2, 0, 2, 0, 0, 2, 1, 2, 0xFE, 0xFD, 0xFF, 1, 2, 3];
        MemoryStream input = new(stream);
        MemoryStream asyncInput = new(stream);
        List<long> positions = [];
        List<long> asyncPositions = [];

        using (DtanReader reader = DtanReader.Open(input, leaveOpen: true))
        {
            positions.Add(input.Position);
            positions.AddRange(reader.ReadEvents().Select(_ => input.Position));
            positions.Add(input.Position);
        }
        await using (DtanReader reader = await DtanReader.OpenAsync(asyncInput, leaveOpen: true, TestContext.Current.CancellationToken))
        {
            asyncPositions.Add(asyncInput.Position);
            await foreach (Event _ in reader.ReadEventsAsync(TestContext.Current.CancellationToken))
            {
                asyncPositions.Add(asyncInput.Position);
            }
            asyncPositions.Add(asyncInput.Position);
        }
        Assert.Equal([10, 16, 18, 19], positions);
        Assert.Equal(positions, asyncPositions);
    }

    [Fact]
    public async Task SyncAndAsyncWriteTheSame()
    {
        Event[] events = [new Clear(), Blocks(1, 0x39, 0xFF), Text(0, "a\u00E9\u20AC\U0001F600"), End, End];
        MemoryStream output = new();
        MemoryStream asyncOutput = new();

        using (DtanWriter writer = DtanWriter.Create(output, Grid))
        {
            Array.ForEach(events, writer.Write);
            writer.Complete();
        }
        await using (DtanWriter writer = await DtanWriter.CreateAsync(asyncOutput, Grid, cancellationToken: TestContext.Current.CancellationToken))
        {
            foreach (Event item in events)
            {
                await writer.WriteAsync(item, TestContext.Current.CancellationToken);
            }
            await writer.CompleteAsync(TestContext.Current.CancellationToken);
        }
        Assert.Equal(output.ToArray(), asyncOutput.ToArray());
        Assert.Equal(
            events.Select(SpecTests.Show),
            DtanReader.Open(new MemoryStream(output.ToArray())).ReadEvents().Select(SpecTests.Show));
    }

    [Fact]
    public void EventsComeBeforeAnError()
    {
        byte[] stream = [.. "dtan"u8, 0, 3, 0, 4, 2, 0, 2, 0, 0, 1, 7, 0];
        using DtanReader reader = DtanReader.Open(new MemoryStream(stream));
        using IEnumerator<Event> events = reader.ReadEvents().GetEnumerator();

        Assert.True(events.MoveNext());
        Assert.Equal("Blocks (0, 0): 07", SpecTests.Show(events.Current));

        DtanException error = Assert.Throws<DtanException>(() => events.MoveNext());

        Assert.Equal((DtanErrorCode.Malformed, 15), (error.Code, error.Offset));
    }

    [Fact]
    public void WriterRefusesBadHeaders()
    {
        Assert.Throws<ArgumentException>(() => DtanWriter.Create(new MemoryStream(), Grid with { Columns = 0 }));
        Assert.Throws<ArgumentException>(
            () => DtanWriter.Create(new MemoryStream(), Grid with { Version = new DtanVersion(0, 1, 0) }));
        Assert.Throws<ArgumentException>(
            () => DtanWriter.Create(new MemoryStream(), Grid with { Columns = 1UL << 32, Rows = 1UL << 32 }));
    }

    [Fact]
    public async Task OnlyCompleteEndsTheStream()
    {
        MemoryStream output = new();

        await using (DtanWriter writer = await DtanWriter.CreateAsync(output, Grid, leaveOpen: true, TestContext.Current.CancellationToken))
        {
            await writer.WriteAsync(Blocks(0, 0x39), TestContext.Current.CancellationToken);
        }
        Assert.NotEqual(0xFF, output.ToArray()[^1]);

        DtanException error = await Assert.ThrowsAsync<DtanException>(
            () => SpecTests.ReadAll(output.ToArray(), Mode.Async));

        Assert.Equal(DtanErrorCode.Truncated, error.Code);
    }

    [Fact]
    public void WriterRefusesUseAfterComplete()
    {
        using DtanWriter writer = DtanWriter.Create(new MemoryStream(), Grid);

        writer.Complete();
        Assert.Throws<InvalidOperationException>(() => writer.Write(Blocks(0)));
        Assert.Throws<InvalidOperationException>(writer.Complete);
    }

    [Fact]
    public void DisposingClosesTheStreamUnlessLeftOpen()
    {
        MemoryStream owned = new();
        MemoryStream kept = new();

        DtanWriter.Create(owned, Grid).Dispose();
        DtanWriter.Create(kept, Grid, leaveOpen: true).Dispose();
        Assert.False(owned.CanWrite);
        Assert.True(kept.CanWrite);
    }

    [Fact]
    public void EventsAreReadOnce()
    {
        MemoryStream output = new();

        using (DtanWriter writer = DtanWriter.Create(output, Grid, leaveOpen: true))
        {
            writer.Complete();
        }
        output.Position = 0;

        using DtanReader reader = DtanReader.Open(output);

        Assert.Equal(Grid, reader.Header);
        Assert.Empty(reader.ReadEvents());
        Assert.Throws<InvalidOperationException>(() => reader.ReadEvents());
    }

    [Fact]
    public void ComposerKeepsItsStateOnRefusal()
    {
        Composer composer = new(Grid);

        composer.Apply(Blocks(3, 0x39));
        composer.Apply(Text(3, "A"));
        composer.Apply(End);
        Assert.Throws<ArgumentException>(() => composer.Apply(Blocks(3, 1, 2)));
        Assert.Throws<ArgumentException>(() => composer.Apply(Text(3, "BC")));
        Assert.Equal(new Cell(new Rune('A'), 0x39), composer[3, 0]);
        composer.Apply(new Clear());
        Assert.Equal(new Cell(null, 0), composer[3, 0]);
        Assert.Throws<ArgumentOutOfRangeException>(() => composer[4, 0]);
    }

    [Fact]
    public void EraserRemovesTheCharacter()
    {
        Composer composer = new(Grid);

        composer.Apply(Text(0, "AB"));
        composer.Apply(Text(1, "\0"));
        Assert.Equal(new Rune('A'), composer[0, 0].Character);
        Assert.Null(composer[1, 0].Character);
    }

    [Fact]
    public void DefaultArraysAreEmpty()
    {
        Composer composer = new(Grid);
        using DtanWriter writer = DtanWriter.Create(new MemoryStream(), Grid);
        BlockRun run = new(new Position(0, 0), default);

        composer.Apply(run);
        writer.Write(run);
        Assert.Equal(new Cell(null, 0), composer[0, 0]);
    }

    [Fact]
    public void VersionsCompareInOrder()
    {
        Assert.True(new DtanVersion(0, 3, 10) > new DtanVersion(0, 3, 9));
        Assert.True(new DtanVersion(1, 0, 0) > new DtanVersion(0, 9, 9));
        Assert.Equal("0.3.0", new Header { Columns = 1, Rows = 1, FrameRate = 0 }.Version.ToString());
    }

    [Fact]
    public void ExceptionCarriesCodeAndOffset()
    {
        DtanException error = Assert.Throws<DtanException>(() => DtanReader.Open(new MemoryStream("dta"u8.ToArray())));

        Assert.Equal(DtanErrorCode.Truncated, error.Code);
        Assert.Equal(3, error.Offset);
        Assert.IsAssignableFrom<IOException>(error);
    }

    [Fact]
    public void ErrorCodesHaveTheSpecValues()
    {
        Assert.Equal(Enumerable.Range(0, 8), Enum.GetValues<DtanErrorCode>().Select(code => (int)code));
    }
}

// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using Xunit;

namespace Dots.Tests;

/// <summary>The behaviour of the API beyond the specification's cases.</summary>
public class ApiTests
{
    private static readonly Header Grid = new() { Columns = 4, Rows = 2, FrameRate = 0 };

    private static readonly EndOfFrame End = new();

    private static Run Blocks(ulong x, params byte[] blocks) => new(new Position(x, 0), [.. blocks]);

    [Fact]
    public void WriterRefusesABadRunAndGoesOn()
    {
        MemoryStream output = new();
        using DotsWriter writer = DotsWriter.Create(output, Grid);

        writer.Write(Blocks(0, 7));

        long written = output.Length;

        Assert.Throws<ArgumentException>(() => writer.Write(Blocks(3, 1, 2)));
        Assert.Throws<ArgumentException>(() => writer.Write(Blocks(4)));
        Assert.Throws<ArgumentNullException>(() => writer.Write(null!));
        Assert.Equal(written, output.Length);
        writer.Write(Blocks(3, 0x47));
        writer.Write(End);
        writer.Complete();
        Assert.Equal(
            ["Blocks (0, 0): 07", "Blocks (3, 0): 47", "EndOfFrame"],
            DotsReader.Open(new MemoryStream(output.ToArray())).ReadEvents().Select(SpecTests.Show));
    }

    [Fact]
    public void WriterRefusesEventsOutOfOrder()
    {
        MemoryStream output = new();
        using DotsWriter writer = DotsWriter.Create(output, Grid);

        writer.Write(new Clear());

        long written = output.Length;

        Assert.Throws<InvalidOperationException>(() => writer.Write(new Clear()));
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
        using DotsWriter writer = DotsWriter.Create(output, Grid);

        Assert.Equal(10, output.Length);
        writer.Write(Blocks(0, 1, 2));
        Assert.Equal(16, output.Length);
        writer.Write(End);
        Assert.Equal(17, output.Length);
    }

    [Fact]
    public async Task TheReaderTakesNoOctetAhead()
    {
        // A header of 10 octets, a run of 6, the end of the frame, end-of-stream, and more.
        byte[] stream = [.. "dots"u8, 0, 3, 0, 4, 2, 0, 2, 0, 0, 2, 1, 2, 0xFE, 0xFF, 1, 2, 3];
        MemoryStream input = new(stream);
        MemoryStream asyncInput = new(stream);
        List<long> positions = [];
        List<long> asyncPositions = [];

        using (DotsReader reader = DotsReader.Open(input, leaveOpen: true))
        {
            positions.Add(input.Position);
            positions.AddRange(reader.ReadEvents().Select(_ => input.Position));
            positions.Add(input.Position);
        }
        await using (DotsReader reader = await DotsReader.OpenAsync(asyncInput, leaveOpen: true, TestContext.Current.CancellationToken))
        {
            asyncPositions.Add(asyncInput.Position);
            await foreach (Event _ in reader.ReadEventsAsync(TestContext.Current.CancellationToken))
            {
                asyncPositions.Add(asyncInput.Position);
            }
            asyncPositions.Add(asyncInput.Position);
        }
        Assert.Equal([10, 16, 17, 18], positions);
        Assert.Equal(positions, asyncPositions);
    }

    [Fact]
    public async Task SyncAndAsyncWriteTheSame()
    {
        Event[] events = [new Clear(), Blocks(1, 0x39, 0xFF), Blocks(0), End, End];
        MemoryStream output = new();
        MemoryStream asyncOutput = new();

        using (DotsWriter writer = DotsWriter.Create(output, Grid))
        {
            Array.ForEach(events, writer.Write);
            writer.Complete();
        }
        await using (DotsWriter writer = await DotsWriter.CreateAsync(asyncOutput, Grid, cancellationToken: TestContext.Current.CancellationToken))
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
            DotsReader.Open(new MemoryStream(output.ToArray())).ReadEvents().Select(SpecTests.Show));
    }

    [Fact]
    public void EventsComeBeforeAnError()
    {
        byte[] stream = [.. "dots"u8, 0, 3, 0, 4, 2, 0, 2, 0, 0, 1, 7, 0];
        using DotsReader reader = DotsReader.Open(new MemoryStream(stream));
        using IEnumerator<Event> events = reader.ReadEvents().GetEnumerator();

        Assert.True(events.MoveNext());
        Assert.Equal("Blocks (0, 0): 07", SpecTests.Show(events.Current));

        DotsException error = Assert.Throws<DotsException>(() => events.MoveNext());

        Assert.Equal((DotsErrorCode.Malformed, 15), (error.Code, error.Offset));
    }

    [Fact]
    public void WriterRefusesBadHeaders()
    {
        Assert.Throws<ArgumentException>(() => DotsWriter.Create(new MemoryStream(), Grid with { Columns = 0 }));
        Assert.Throws<ArgumentException>(
            () => DotsWriter.Create(new MemoryStream(), Grid with { Version = new DotsVersion(0, 1, 0) }));
        Assert.Throws<ArgumentException>(
            () => DotsWriter.Create(new MemoryStream(), Grid with { Columns = 1UL << 32, Rows = 1UL << 32 }));
    }

    [Fact]
    public async Task OnlyCompleteEndsTheStream()
    {
        MemoryStream output = new();

        await using (DotsWriter writer = await DotsWriter.CreateAsync(output, Grid, leaveOpen: true, TestContext.Current.CancellationToken))
        {
            await writer.WriteAsync(Blocks(0, 0x39), TestContext.Current.CancellationToken);
        }
        Assert.NotEqual(0xFF, output.ToArray()[^1]);

        DotsException error = await Assert.ThrowsAsync<DotsException>(
            () => SpecTests.ReadAll(output.ToArray(), Mode.Async));

        Assert.Equal(DotsErrorCode.Truncated, error.Code);
    }

    [Fact]
    public void WriterRefusesUseAfterComplete()
    {
        using DotsWriter writer = DotsWriter.Create(new MemoryStream(), Grid);

        writer.Complete();
        Assert.Throws<InvalidOperationException>(() => writer.Write(Blocks(0)));
        Assert.Throws<InvalidOperationException>(writer.Complete);
    }

    [Fact]
    public void DisposingClosesTheStreamUnlessLeftOpen()
    {
        MemoryStream owned = new();
        MemoryStream kept = new();

        DotsWriter.Create(owned, Grid).Dispose();
        DotsWriter.Create(kept, Grid, leaveOpen: true).Dispose();
        Assert.False(owned.CanWrite);
        Assert.True(kept.CanWrite);
    }

    [Fact]
    public void EventsAreReadOnce()
    {
        MemoryStream output = new();

        using (DotsWriter writer = DotsWriter.Create(output, Grid, leaveOpen: true))
        {
            writer.Complete();
        }
        output.Position = 0;

        using DotsReader reader = DotsReader.Open(output);

        Assert.Equal(Grid, reader.Header);
        Assert.Empty(reader.ReadEvents());
        Assert.Throws<InvalidOperationException>(() => reader.ReadEvents());
    }

    [Fact]
    public void ComposerKeepsItsStateOnRefusal()
    {
        Composer composer = new(Grid);

        composer.Apply(Blocks(3, 0x39));
        composer.Apply(End);
        Assert.Throws<ArgumentException>(() => composer.Apply(Blocks(3, 1, 2)));
        Assert.Equal(0x39, composer[3, 0]);
        composer.Apply(new Clear());
        Assert.Equal(0, composer[3, 0]);
        Assert.Throws<ArgumentOutOfRangeException>(() => composer[4, 0]);
    }

    [Fact]
    public void DefaultArraysAreEmpty()
    {
        Composer composer = new(Grid);
        using DotsWriter writer = DotsWriter.Create(new MemoryStream(), Grid);
        Run run = new(new Position(0, 0), default);

        composer.Apply(run);
        writer.Write(run);
        Assert.Equal(0x00, composer[0, 0]);
    }

    [Fact]
    public void VersionsCompareInOrder()
    {
        Assert.True(new DotsVersion(0, 3, 10) > new DotsVersion(0, 3, 9));
        Assert.True(new DotsVersion(1, 0, 0) > new DotsVersion(0, 9, 9));
        Assert.Equal("0.3.0", new Header { Columns = 1, Rows = 1, FrameRate = 0 }.Version.ToString());
    }

    [Fact]
    public void ExceptionCarriesCodeAndOffset()
    {
        DotsException error = Assert.Throws<DotsException>(() => DotsReader.Open(new MemoryStream("dot"u8.ToArray())));

        Assert.Equal(DotsErrorCode.Truncated, error.Code);
        Assert.Equal(3, error.Offset);
        Assert.IsAssignableFrom<IOException>(error);
    }

    [Fact]
    public void ErrorCodesHaveTheSpecValues()
    {
        Assert.Equal(Enumerable.Range(0, 7), Enum.GetValues<DotsErrorCode>().Select(code => (int)code));
    }
}

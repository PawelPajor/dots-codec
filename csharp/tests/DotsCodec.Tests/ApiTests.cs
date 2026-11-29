// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;
using System.Collections.Immutable;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading.Tasks;
using Xunit;

namespace Dots.Tests;

/// <summary>The behaviour of the API beyond the specification's cases.</summary>
public class ApiTests
{
    private static readonly Header Grid = new() { Columns = 4, Rows = 2, FrameRate = 0, ContainsText = true };

    private static Frame Blocks(ulong x, params byte[] blocks) =>
        new(false, [new BlockRun(new Position(x, 0), [.. blocks])], []);

    private static Frame Text(ulong x, string text) =>
        new(false, [], [new TextRun(new Position(x, 0), text)]);

    [Fact]
    public void WriterRefusesBadFramesBeforeWriting()
    {
        MemoryStream output = new();
        using DotsWriter writer = DotsWriter.Create(output, Grid);
        long header = output.Length;

        Assert.Throws<ArgumentException>(() => writer.Write(Blocks(3, 1, 2)));
        Assert.Throws<ArgumentException>(() => writer.Write(Text(0, "\uD800")));
        Assert.Throws<ArgumentException>(() => writer.Write(Text(4, "")));
        Assert.Equal(header, output.Length);
        writer.Write(Text(3, "€"));
        Assert.True(output.Length > header);
    }

    [Fact]
    public void WriterRefusesTextWithoutTheFlag()
    {
        using DotsWriter writer = DotsWriter.Create(new MemoryStream(), Grid with { ContainsText = false });

        Assert.Throws<ArgumentException>(() => writer.Write(Text(0, "A")));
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
    public void FramesAreReadOnce()
    {
        MemoryStream output = new();

        using (DotsWriter writer = DotsWriter.Create(output, Grid, leaveOpen: true))
        {
            writer.Complete();
        }
        output.Position = 0;

        using DotsReader reader = DotsReader.Open(output);

        Assert.Equal(Grid, reader.Header);
        Assert.Empty(reader.ReadFrames());
        Assert.Throws<InvalidOperationException>(() => reader.ReadFrames());
    }

    [Fact]
    public void ComposerKeepsItsStateOnRefusal()
    {
        Composer composer = new(Grid);

        composer.Apply(new Frame(false, [new BlockRun(new Position(0, 1), [0x39])], [new TextRun(new Position(1, 1), "A")]));
        Assert.Throws<ArgumentException>(
            () => composer.Apply(new Frame(true, [new BlockRun(new Position(0, 1), [0xFF])], [new TextRun(new Position(3, 1), "BC")])));
        Assert.Equal(new Cell(null, 0x39), composer[0, 1]);
        Assert.Equal(new Cell(new Rune('A'), 0x00), composer[1, 1]);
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
        using DotsWriter writer = DotsWriter.Create(new MemoryStream(), Grid);
        Frame frame = new(false, default, default);

        composer.Apply(frame);
        writer.Write(frame);
        Assert.Equal(new Cell(null, 0), composer[0, 0]);
    }

    [Fact]
    public void VersionsCompareInOrder()
    {
        Assert.True(new DotsVersion(0, 2, 10) > new DotsVersion(0, 2, 9));
        Assert.True(new DotsVersion(1, 0, 0) > new DotsVersion(0, 9, 9));
        Assert.Equal("0.2.0", new Header { Columns = 1, Rows = 1, FrameRate = 0, ContainsText = false }.Version.ToString());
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
        Assert.Equal(Enumerable.Range(0, 9), Enum.GetValues<DotsErrorCode>().Select(code => (int)code));
    }
}

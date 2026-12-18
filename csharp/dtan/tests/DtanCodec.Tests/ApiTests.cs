// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;
using System.Collections.Immutable;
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

    private static Frame Blocks(ulong x, params byte[] blocks) =>
        new(false, [new BlockRun(new Position(x, 0), [.. blocks])], []);

    private static Frame Text(ulong x, string text) =>
        new(false, [], [new TextRun(new Position(x, 0), text)]);

    [Fact]
    public void WriterRefusesBadFramesBeforeWriting()
    {
        MemoryStream output = new();
        using DtanWriter writer = DtanWriter.Create(output, Grid);
        long header = output.Length;

        Assert.Throws<ArgumentException>(() => writer.Write(Blocks(3, 1, 2)));
        Assert.Throws<ArgumentException>(() => writer.Write(Text(0, "\uD800")));
        Assert.Throws<ArgumentException>(() => writer.Write(Text(4, "")));
        Assert.Equal(header, output.Length);
        writer.Write(Text(3, "€"));
        Assert.True(output.Length > header);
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
    public void FramesAreReadOnce()
    {
        MemoryStream output = new();

        using (DtanWriter writer = DtanWriter.Create(output, Grid, leaveOpen: true))
        {
            writer.Complete();
        }
        output.Position = 0;

        using DtanReader reader = DtanReader.Open(output);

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
        using DtanWriter writer = DtanWriter.Create(new MemoryStream(), Grid);
        Frame frame = new(false, default, default);

        composer.Apply(frame);
        writer.Write(frame);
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

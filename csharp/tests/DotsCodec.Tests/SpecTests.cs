// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Threading.Tasks;
using Tomlyn;
using Tomlyn.Model;
using Xunit;

namespace Dots.Tests;

/// <summary>How a test hands the stream to the reader.</summary>
public enum Mode
{
    Sync,
    Async,
    OneOctetAtATime,
}

/// <summary>The validation suite and the examples of the specification.</summary>
public class SpecTests
{
    private static readonly string Spec = typeof(SpecTests).Assembly
        .GetCustomAttributes<AssemblyMetadataAttribute>()
        .Single(attribute => attribute.Key == "Spec").Value!;

    public static TheoryData<string, Mode> Accept => Cases("accept");

    public static TheoryData<string, Mode> Reject => Cases("reject");

    public static TheoryData<string> Streams => new(
        Names("validation-suite/accept").Concat(Names("examples")));

    [Theory]
    [MemberData(nameof(Accept))]
    public async Task AcceptCase(string name, Mode mode)
    {
        string path = Path.Combine(Spec, "validation-suite/accept", name);
        TomlTable header = (TomlTable)Meta(path)["header"];
        (Header read, List<Frame> frames) = await ReadAll(File.ReadAllBytes(path + ".dots"), mode);

        Assert.Equal((string)header["dots-version"], read.Version.ToString());
        Assert.Equal((bool)header["contains-text"], read.ContainsText);
        Assert.Equal((ulong)(long)header["columns"], read.Columns);
        Assert.Equal((ulong)(long)header["rows"], read.Rows);
        Assert.Equal(ulong.Parse((string)header["frame-rate"]), read.FrameRate);
        Assert.Equal(Normal(File.ReadAllText(path + ".surface", Encoding.UTF8)), Surface(read, frames));
    }

    [Theory]
    [MemberData(nameof(Reject))]
    public async Task RejectCase(string name, Mode mode)
    {
        string path = Path.Combine(Spec, "validation-suite/reject", name);
        TomlTable meta = Meta(path);
        DotsException error = await Assert.ThrowsAsync<DotsException>(
            () => ReadAll(File.ReadAllBytes(path + ".dots"), mode));

        Assert.Equal((string)meta["code"], Snake(error.Code));
        Assert.Equal((long)meta["offset"], error.Offset);
    }

    [Theory]
    [MemberData(nameof(Streams))]
    public async Task RoundTrip(string path)
    {
        (Header header, List<Frame> frames) = await ReadAll(File.ReadAllBytes(path), Mode.Sync);
        MemoryStream output = new();

        using (DotsWriter writer = DotsWriter.Create(output, header, leaveOpen: true))
        {
            foreach (Frame frame in frames)
            {
                writer.Write(frame);
            }
            writer.Complete();
        }

        (Header again, List<Frame> framesAgain) = await ReadAll(output.ToArray(), Mode.Sync);

        Assert.Equal(header, again);
        Assert.Equal(frames.Select(Show), framesAgain.Select(Show));
    }

    internal static async Task<(Header, List<Frame>)> ReadAll(byte[] bytes, Mode mode)
    {
        List<Frame> frames = [];

        if (mode == Mode.Async)
        {
            await using DotsReader reader = await DotsReader.OpenAsync(new MemoryStream(bytes));

            await foreach (Frame frame in reader.ReadFramesAsync())
            {
                frames.Add(frame);
            }
            return (reader.Header, frames);
        }

        Stream stream = mode == Mode.Sync ? new MemoryStream(bytes) : new OneOctetStream(bytes);
        using DotsReader syncReader = DotsReader.Open(stream);

        frames.AddRange(syncReader.ReadFrames());
        return (syncReader.Header, frames);
    }

    /// <summary>A frame as text, since records compare arrays by reference.</summary>
    internal static string Show(Frame frame) =>
        $"{frame.Clear} "
        + string.Join(" ", frame.Blocks.Select(run => $"{run.Position}:{Convert.ToHexString(run.Blocks.AsSpan())}"))
        + " | "
        + string.Join(" ", frame.Texts.Select(run => $"{run.Position}:{Convert.ToHexString(Encoding.UTF8.GetBytes(run.Text))}"));

    private static TheoryData<string, Mode> Cases(string kind)
    {
        TheoryData<string, Mode> data = [];

        foreach (string path in Names("validation-suite/" + kind))
        {
            foreach (Mode mode in Enum.GetValues<Mode>())
            {
                data.Add(Path.GetFileNameWithoutExtension(path), mode);
            }
        }
        return data;
    }

    private static IEnumerable<string> Names(string directory) =>
        Directory.GetFiles(Path.Combine(Spec, directory), "*.dots").Order(StringComparer.Ordinal);

    private static TomlTable Meta(string path) => TomlSerializer.Deserialize<TomlTable>(File.ReadAllText(path + ".meta"))!;

    /// <summary>A code as the specification writes it, e.g. <c>OUTSIDE_GRID</c>.</summary>
    private static string Snake(DotsErrorCode code) =>
        string.Concat(code.ToString().Select((c, i) => i > 0 && char.IsUpper(c) ? "_" + c : c.ToString()))
            .ToUpperInvariant();

    /// <summary>The surface of every frame, as the <c>.surface</c> files hold it.</summary>
    private static string Surface(Header header, List<Frame> frames)
    {
        Composer composer = new(header);
        StringBuilder surface = new();

        foreach (Frame frame in frames)
        {
            composer.Apply(frame);
            for (ulong y = 0; y < header.Rows; ++y)
            {
                for (ulong x = 0; x < header.Columns; ++x)
                {
                    Cell cell = composer[x, y];

                    surface.Append((cell.Character ?? Braille(cell.Block)).ToString());
                }
            }
        }
        return Normal(surface.ToString());
    }

    /// <summary>The Braille pattern of a block (Section 5 of dots-content.md).</summary>
    private static Rune Braille(byte block)
    {
        ReadOnlySpan<int> added = [0x01, 0x08, 0x02, 0x10, 0x04, 0x20, 0x40, 0x80];
        int value = 0x2800;

        for (int bit = 0; bit < 8; ++bit)
        {
            if ((block & (1 << bit)) != 0)
            {
                value += added[bit];
            }
        }
        return new Rune(value);
    }

    /// <summary>U+2800 and U+0020 both stand for an empty cell.</summary>
    private static string Normal(string surface) => surface.Replace(' ', '⠀');

    /// <summary>A stream that gives one octet per read.</summary>
    private sealed class OneOctetStream(byte[] bytes) : MemoryStream(bytes)
    {
        public override int Read(Span<byte> buffer) => base.Read(buffer[..Math.Min(1, buffer.Length)]);
    }
}

// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using Tomlyn;
using Tomlyn.Model;
using Xunit;

namespace Dtan.Tests;

/// <summary>The validation suite and the examples of the specification.</summary>
public class SpecTests
{
    private static readonly string Spec = typeof(SpecTests).Assembly
        .GetCustomAttributes<AssemblyMetadataAttribute>()
        .Single(attribute => attribute.Key == "Spec").Value!;

    public static TheoryData<string> Accept => Cases("accept");

    public static TheoryData<string> Reject => Cases("reject");

    public static TheoryData<string> Streams => new(
        Names("dtan/validation-suite/accept").Concat(Names("dtan/examples")));

    [Theory]
    [MemberData(nameof(Accept))]
    public void AcceptCase(string name)
    {
        string path = Path.Combine(Spec, "dtan/validation-suite/accept", name);
        TomlTable header = (TomlTable)Meta(path)["header"];
        (Header read, List<Event> events) = ReadAll(File.ReadAllBytes(path + ".dtan"));

        Assert.Equal((string)header["dtan-version"], read.Version.ToString());
        Assert.Equal((ulong)(long)header["columns"], read.Columns);
        Assert.Equal((ulong)(long)header["rows"], read.Rows);
        Assert.Equal(ulong.Parse((string)header["frame-rate"]), read.FrameRate);
        Assert.Equal(Normal(File.ReadAllText(path + ".surface", Encoding.UTF8)), Surface(read, events));
    }

    [Theory]
    [MemberData(nameof(Reject))]
    public void RejectCase(string name)
    {
        string path = Path.Combine(Spec, "dtan/validation-suite/reject", name);
        TomlTable meta = Meta(path);
        DtanException error = Assert.Throws<DtanException>(
            () => ReadAll(File.ReadAllBytes(path + ".dtan")));

        Assert.Equal((string)meta["code"], Snake(error.Code));
        Assert.Equal((long)meta["offset"], error.Offset);
    }

    [Theory]
    [MemberData(nameof(Streams))]
    public void RoundTrip(string path)
    {
        (Header header, List<Event> events) = ReadAll(File.ReadAllBytes(path));
        MemoryStream output = new();

        using (DtanWriter writer = DtanWriter.Create(output, header, leaveOpen: true))
        {
            foreach (Event item in events)
            {
                writer.Write(item);
            }
            writer.Complete();
        }

        (Header again, List<Event> eventsAgain) = ReadAll(output.ToArray());

        Assert.Equal(header, again);
        Assert.Equal(events.Select(Show), eventsAgain.Select(Show));
    }

    internal static (Header, List<Event>) ReadAll(byte[] bytes)
    {
        using DtanReader reader = DtanReader.Open(new MemoryStream(bytes));

        return (reader.Header, [.. reader.ReadEvents()]);
    }

    /// <summary>An event as text, since records compare arrays by reference.</summary>
    internal static string Show(Event item) => item switch
    {
        BlockRun run => $"Blocks ({run.Position.X}, {run.Position.Y}): {Convert.ToHexString(run.Blocks.AsSpan())}",
        TextRun run => $"Text ({run.Position.X}, {run.Position.Y}): {Convert.ToHexString(Encoding.UTF8.GetBytes(run.Text))}",
        _ => item.GetType().Name,
    };

    private static TheoryData<string> Cases(string kind) =>
        new(Names("dtan/validation-suite/" + kind).Select(path => Path.GetFileNameWithoutExtension(path)));

    private static IEnumerable<string> Names(string directory) =>
        Directory.GetFiles(Path.Combine(Spec, directory), "*.dtan").Order(StringComparer.Ordinal);

    private static TomlTable Meta(string path) => TomlSerializer.Deserialize<TomlTable>(File.ReadAllText(path + ".meta"))!;

    /// <summary>A code as the specification writes it, e.g. <c>OUTSIDE_GRID</c>.</summary>
    private static string Snake(DtanErrorCode code) =>
        string.Concat(code.ToString().Select((c, i) => i > 0 && char.IsUpper(c) ? "_" + c : c.ToString()))
            .ToUpperInvariant();

    /// <summary>The surface of every frame, as the <c>.surface</c> files hold it.</summary>
    private static string Surface(Header header, List<Event> events)
    {
        Composer composer = new(header);
        StringBuilder surface = new();

        foreach (Event item in events)
        {
            composer.Apply(item);
            if (item is not EndOfFrame)
            {
                continue;
            }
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

    /// <summary>The Braille pattern of a block (Section 5 of dtan/content.md).</summary>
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
}

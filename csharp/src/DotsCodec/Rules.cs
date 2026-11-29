// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;
using System.Buffers;
using System.Text;

namespace Dots;

/// <summary>Checks that a header or frame makes a well-formed stream.</summary>
internal static class Rules
{
    public static void CheckHeader(Header header)
    {
        ArgumentNullException.ThrowIfNull(header);
        if (header.Version.Major != 0 || header.Version.Minor != 2)
        {
            throw new ArgumentException($"Version {header.Version} is not 0.2.", nameof(header));
        }
        if (header.Columns == 0 || header.Rows == 0)
        {
            throw new ArgumentException("The grid has no cells.", nameof(header));
        }
        if (header.Rows > ulong.MaxValue / header.Columns)
        {
            throw new ArgumentException("The grid has more than 2^64 - 1 cells.", nameof(header));
        }
    }

    public static void CheckFrame(Header header, Frame frame)
    {
        ArgumentNullException.ThrowIfNull(frame);
        foreach (BlockRun run in Runs(frame.Blocks))
        {
            ArgumentNullException.ThrowIfNull(run, nameof(frame));
            CheckRun(header, run.Position, (ulong)Blocks(run).Length);
        }
        foreach (TextRun run in Runs(frame.Texts))
        {
            ArgumentNullException.ThrowIfNull(run, nameof(frame));
            ArgumentNullException.ThrowIfNull(run.Text, nameof(frame));
            if (!header.ContainsText)
            {
                throw new ArgumentException("A text run while the header has no text.", nameof(frame));
            }
            CheckRun(header, run.Position, Characters(run.Text));
        }
    }

    /// <summary>The runs, none for a default array.</summary>
    public static ReadOnlySpan<T> Runs<T>(System.Collections.Immutable.ImmutableArray<T> runs) =>
        runs.IsDefault ? [] : runs.AsSpan();

    /// <summary>The blocks of a run, none for a default array.</summary>
    public static ReadOnlySpan<byte> Blocks(BlockRun run) =>
        run.Blocks.IsDefault ? [] : run.Blocks.AsSpan();

    private static void CheckRun(Header header, Position position, ulong cells)
    {
        if (position.X >= header.Columns || position.Y >= header.Rows)
        {
            throw new ArgumentException($"Run at {position} is outside the grid.", "frame");
        }
        if (cells > header.Columns - position.X)
        {
            throw new ArgumentException($"Run at {position} passes the end of its row.", "frame");
        }
    }

    private static ulong Characters(string text)
    {
        ReadOnlySpan<char> rest = text;
        ulong count = 0;

        while (!rest.IsEmpty)
        {
            if (Rune.DecodeFromUtf16(rest, out _, out int used) != OperationStatus.Done)
            {
                throw new ArgumentException("Text that is not well-formed UTF-16.", "frame");
            }
            rest = rest[used..];
            ++count;
        }
        return count;
    }
}

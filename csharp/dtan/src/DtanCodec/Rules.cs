// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;
using System.Buffers;
using System.Collections.Immutable;
using System.Text;

namespace Dtan;

/// <summary>Checks that a header or event makes a well-formed stream.</summary>
internal static class Rules
{
    public static void CheckHeader(Header header)
    {
        ArgumentNullException.ThrowIfNull(header);
        if (header.Version.Major != 0 || header.Version.Minor != 3)
        {
            throw new ArgumentException($"Version {header.Version} is not 0.3.", nameof(header));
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

    public static void CheckEvent(Header header, Event item)
    {
        ArgumentNullException.ThrowIfNull(item);
        switch (item)
        {
            case BlockRun run:
                CheckRun(header, run.Position, (ulong)Blocks(run).Length);
                break;
            case TextRun run:
                ArgumentNullException.ThrowIfNull(run.Text, nameof(item));
                CheckRun(header, run.Position, Characters(run.Text));
                break;
        }
    }

    /// <summary>The blocks of a run, none for a default array.</summary>
    public static ImmutableArray<byte> Blocks(BlockRun run) => run.Blocks.IsDefault ? [] : run.Blocks;

    private static void CheckRun(Header header, Position position, ulong cells)
    {
        if (position.X >= header.Columns || position.Y >= header.Rows)
        {
            throw new ArgumentException($"Run at {position} is outside the grid.", "item");
        }
        if (cells > header.Columns - position.X)
        {
            throw new ArgumentException($"Run at {position} passes the end of its row.", "item");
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
                throw new ArgumentException("Text that is not well-formed UTF-16.", "item");
            }
            rest = rest[used..];
            ++count;
        }
        return count;
    }
}

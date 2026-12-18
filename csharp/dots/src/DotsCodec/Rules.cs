// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;

namespace Dots;

/// <summary>Checks that a header or frame makes a well-formed stream.</summary>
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

    public static void CheckFrame(Header header, Frame frame)
    {
        ArgumentNullException.ThrowIfNull(frame);
        foreach (Run run in Runs(frame.Runs))
        {
            ArgumentNullException.ThrowIfNull(run, nameof(frame));
            CheckRun(header, run.Position, (ulong)Blocks(run).Length);
        }
    }

    /// <summary>The runs, none for a default array.</summary>
    public static ReadOnlySpan<T> Runs<T>(System.Collections.Immutable.ImmutableArray<T> runs) =>
        runs.IsDefault ? [] : runs.AsSpan();

    /// <summary>The blocks of a run, none for a default array.</summary>
    public static ReadOnlySpan<byte> Blocks(Run run) =>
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
}

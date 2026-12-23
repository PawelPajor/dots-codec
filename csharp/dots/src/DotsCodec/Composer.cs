// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;

namespace Dots;

/// <summary>The state of the grid: events applied in stream order, from
/// the initial state.</summary>
public sealed class Composer
{
    private readonly byte[] _blocks;

    /// <summary>Creates a grid in the initial state: every block 0x00.</summary>
    /// <param name="header">The header of the stream.</param>
    /// <exception cref="ArgumentException">The header is not valid.</exception>
    /// <exception cref="ArgumentOutOfRangeException">The grid is too large
    /// to hold in memory.</exception>
    public Composer(Header header)
    {
        Rules.CheckHeader(header);

        ulong cells = header.Columns * header.Rows;

        if (cells > (ulong)Array.MaxLength)
        {
            throw new ArgumentOutOfRangeException(nameof(header), "The grid is too large to hold in memory.");
        }
        Header = header;
        _blocks = new byte[cells];
    }

    /// <summary>The header of the stream.</summary>
    public Header Header { get; }

    /// <summary>The block of a cell: bit <c>n</c> is pixel <c>n</c>, in
    /// row-major order.</summary>
    /// <param name="x">Its column.</param>
    /// <param name="y">Its row.</param>
    /// <exception cref="ArgumentOutOfRangeException">The cell is outside
    /// the grid.</exception>
    public byte this[ulong x, ulong y]
    {
        get
        {
            ArgumentOutOfRangeException.ThrowIfGreaterThanOrEqual(x, Header.Columns);
            ArgumentOutOfRangeException.ThrowIfGreaterThanOrEqual(y, Header.Rows);
            return _blocks[Index(x, y)];
        }
    }

    /// <summary>Applies an event. At an <see cref="EndOfFrame"/>, the state
    /// is the one the frame leaves.</summary>
    /// <param name="item">The event.</param>
    /// <exception cref="ArgumentException">The run doesn't fit the grid.
    /// The state is unchanged.</exception>
    public void Apply(Event item)
    {
        Rules.CheckEvent(Header, item);
        switch (item)
        {
            case Clear:
                Array.Clear(_blocks);
                break;
            case Run run:
                Rules.Blocks(run).CopyTo(_blocks, Index(run.Position.X, run.Position.Y));
                break;
        }
    }

    private int Index(ulong x, ulong y) => (int)(y * Header.Columns + x);
}

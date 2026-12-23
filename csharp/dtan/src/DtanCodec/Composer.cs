// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;
using System.Text;

namespace Dtan;

/// <summary>The state of the grid: events applied in stream order, from
/// the initial state.</summary>
public sealed class Composer
{
    private const int None = -1;

    private readonly byte[] _blocks;
    private readonly int[] _characters;

    /// <summary>Creates a grid in the initial state: every block 0x00, and
    /// no character.</summary>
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
        _characters = new int[cells];
        Array.Fill(_characters, None);
    }

    /// <summary>The header of the stream.</summary>
    public Header Header { get; }

    /// <summary>The content of a cell.</summary>
    /// <param name="x">Its column.</param>
    /// <param name="y">Its row.</param>
    /// <exception cref="ArgumentOutOfRangeException">The cell is outside
    /// the grid.</exception>
    public Cell this[ulong x, ulong y]
    {
        get
        {
            ArgumentOutOfRangeException.ThrowIfGreaterThanOrEqual(x, Header.Columns);
            ArgumentOutOfRangeException.ThrowIfGreaterThanOrEqual(y, Header.Rows);

            int index = Index(x, y);
            int character = _characters[index];

            return new Cell(character == None ? null : new Rune(character), _blocks[index]);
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
                Array.Fill(_characters, None);
                break;
            case BlockRun run:
                Rules.Blocks(run).CopyTo(_blocks, Index(run.Position.X, run.Position.Y));
                break;
            case TextRun run:
                int index = Index(run.Position.X, run.Position.Y);

                foreach (Rune character in run.Text.EnumerateRunes())
                {
                    _characters[index] = character.Value == 0 ? None : character.Value;
                    ++index;
                }
                break;
        }
    }

    private int Index(ulong x, ulong y) => (int)(y * Header.Columns + x);
}

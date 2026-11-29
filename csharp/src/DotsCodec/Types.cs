// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;
using System.Collections.Immutable;
using System.Text;

namespace Dots;

/// <summary>A <c>dots-version</c>: <c>major.minor.update</c>.</summary>
/// <param name="Major">The major version.</param>
/// <param name="Minor">The minor version.</param>
/// <param name="Update">The update.</param>
public readonly record struct DotsVersion(ulong Major, ulong Minor, ulong Update)
    : IComparable<DotsVersion>
{
    /// <summary>Compares by <see cref="Major"/>, then <see cref="Minor"/>,
    /// then <see cref="Update"/>.</summary>
    /// <param name="other">The version to compare with.</param>
    /// <returns>Below 0, 0 or above 0, as for <see cref="IComparable{T}"/>.</returns>
    public int CompareTo(DotsVersion other)
    {
        int result = Major.CompareTo(other.Major);

        if (result == 0)
        {
            result = Minor.CompareTo(other.Minor);
        }
        return result != 0 ? result : Update.CompareTo(other.Update);
    }

    /// <summary>Whether <paramref name="left"/> is below <paramref name="right"/>.</summary>
    /// <param name="left">A version.</param>
    /// <param name="right">A version.</param>
    /// <returns>The result.</returns>
    public static bool operator <(DotsVersion left, DotsVersion right) => left.CompareTo(right) < 0;

    /// <summary>Whether <paramref name="left"/> is above <paramref name="right"/>.</summary>
    /// <param name="left">A version.</param>
    /// <param name="right">A version.</param>
    /// <returns>The result.</returns>
    public static bool operator >(DotsVersion left, DotsVersion right) => left.CompareTo(right) > 0;

    /// <summary>Whether <paramref name="left"/> is at most <paramref name="right"/>.</summary>
    /// <param name="left">A version.</param>
    /// <param name="right">A version.</param>
    /// <returns>The result.</returns>
    public static bool operator <=(DotsVersion left, DotsVersion right) => left.CompareTo(right) <= 0;

    /// <summary>Whether <paramref name="left"/> is at least <paramref name="right"/>.</summary>
    /// <param name="left">A version.</param>
    /// <param name="right">A version.</param>
    /// <returns>The result.</returns>
    public static bool operator >=(DotsVersion left, DotsVersion right) => left.CompareTo(right) >= 0;

    /// <summary>The version as <c>major.minor.update</c>.</summary>
    /// <returns>For example <c>0.2.0</c>.</returns>
    public override string ToString() => $"{Major}.{Minor}.{Update}";
}

/// <summary>The header of a stream.</summary>
public sealed record Header
{
    /// <summary>The width of the grid, in cells.</summary>
    public required ulong Columns { get; init; }

    /// <summary>The height of the grid, in cells.</summary>
    public required ulong Rows { get; init; }

    /// <summary>The frame rate in Hz, or 0 to show each frame as soon as
    /// it is read.</summary>
    public required ulong FrameRate { get; init; }

    /// <summary>Whether text layers may hold runs.</summary>
    public required bool ContainsText { get; init; }

    /// <summary>The <c>dots-version</c>, 0.2.0 by default.</summary>
    public DotsVersion Version { get; init; } = new(0, 2, 0);
}

/// <summary>A cell of the grid: <c>X</c> is its column and <c>Y</c> its row,
/// each counted from 0.</summary>
/// <param name="X">The column.</param>
/// <param name="Y">The row.</param>
public readonly record struct Position(ulong X, ulong Y);

/// <summary>A run of the block layer: one block per octet, from
/// <paramref name="Position"/> to the right.</summary>
/// <param name="Position">The cell of the first block.</param>
/// <param name="Blocks">The blocks.</param>
public sealed record BlockRun(Position Position, ImmutableArray<byte> Blocks);

/// <summary>A run of the text layer: one character per Unicode scalar
/// value, from <paramref name="Position"/> to the right. U+0000 removes
/// the character of its cell.</summary>
/// <param name="Position">The cell of the first character.</param>
/// <param name="Text">The characters.</param>
public sealed record TextRun(Position Position, string Text);

/// <summary>A frame: an optional clear, then its block runs, then its
/// text runs, in stream order.</summary>
/// <param name="Clear">Whether the frame starts from the initial state.</param>
/// <param name="Blocks">The runs of the block layer.</param>
/// <param name="Texts">The runs of the text layer.</param>
public sealed record Frame(bool Clear, ImmutableArray<BlockRun> Blocks, ImmutableArray<TextRun> Texts);

/// <summary>The content of a cell.</summary>
/// <param name="Character">Its character, or <see langword="null"/> if it has none.</param>
/// <param name="Block">Its block: bit <c>n</c> is pixel <c>n</c>, in row-major order.</param>
public readonly record struct Cell(Rune? Character, byte Block);

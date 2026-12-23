// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;
using System.Collections.Immutable;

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
    /// <returns>For example <c>0.3.0</c>.</returns>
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

    /// <summary>The <c>dots-version</c>, 0.3.0 by default.</summary>
    public DotsVersion Version { get; init; } = new(0, 3, 0);
}

/// <summary>A cell of the grid: <c>X</c> is its column and <c>Y</c> its row,
/// each counted from 0.</summary>
/// <param name="X">The column.</param>
/// <param name="Y">The row.</param>
public readonly record struct Position(ulong X, ulong Y);

/// <summary>A part of a frame, in stream order: a <see cref="Clear"/>, if
/// the frame has one, then each run, then an <see cref="EndOfFrame"/>.</summary>
public abstract record Event
{
    private protected Event()
    {
    }
}

/// <summary>A clear: the frame it begins starts from the initial state.</summary>
public sealed record Clear : Event;

/// <summary>A run: one block per octet, from <paramref name="Position"/>
/// to the right.</summary>
/// <param name="Position">The cell of the first block.</param>
/// <param name="Blocks">The blocks.</param>
public sealed record Run(Position Position, ImmutableArray<byte> Blocks) : Event;

/// <summary>The end of a frame.</summary>
public sealed record EndOfFrame : Event;

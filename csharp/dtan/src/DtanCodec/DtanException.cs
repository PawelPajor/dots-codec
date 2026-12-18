// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System.IO;

namespace Dtan;

/// <summary>The codes of the specification's errors, with its values.</summary>
public enum DtanErrorCode
{
    /// <summary>The stream is well-formed. No <see cref="DtanException"/> carries it.</summary>
    Ok = 0,

    /// <summary><c>dtan-version</c> is not one the specification specifies.</summary>
    UnsupportedVersion = 1,

    /// <summary>A field matches the grammar but its value is not allowed.</summary>
    InvalidValue = 2,

    /// <summary>A position, or decoded content, falls outside the grid.</summary>
    OutsideGrid = 3,

    /// <summary>The stream ends before <c>end-of-stream</c>.</summary>
    Truncated = 4,

    /// <summary>An octet that does not match the grammar.</summary>
    Malformed = 5,

    /// <summary>A value, read or computed, is above 2^64 - 1.</summary>
    TooLarge = 6,

    /// <summary>Text data that is not well-formed UTF-8.</summary>
    InvalidText = 7,
}

/// <summary>A stream that is not well-formed: the specification's code and
/// offset of its first violated requirement.</summary>
public sealed class DtanException : IOException
{
    /// <summary>Creates the error.</summary>
    /// <param name="code">The code.</param>
    /// <param name="offset">The offset in the stream.</param>
    public DtanException(DtanErrorCode code, long offset)
        : base($"{code} at offset {offset}")
    {
        Code = code;
        Offset = offset;
    }

    /// <summary>What kind of failure it is.</summary>
    public DtanErrorCode Code { get; }

    /// <summary>The number of octets in the stream before the failure.</summary>
    public long Offset { get; }
}

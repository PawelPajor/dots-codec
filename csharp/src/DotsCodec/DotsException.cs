// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System.IO;

namespace Dots;

/// <summary>The codes of the specification's errors, with its values.</summary>
public enum DotsErrorCode
{
    /// <summary>The stream is well-formed. No <see cref="DotsException"/> carries it.</summary>
    Ok = 0,

    /// <summary><c>dots-version</c> is not one the specification specifies.</summary>
    UnsupportedVersion = 1,

    /// <summary>A field matches the grammar but its value is not allowed.</summary>
    InvalidValue = 2,

    /// <summary>A run in the text layer while <c>contains-text</c> is 0.</summary>
    UnexpectedText = 3,

    /// <summary>A position, or decoded content, falls outside the grid.</summary>
    OutsideGrid = 4,

    /// <summary>The stream ends before <c>end-of-stream</c>.</summary>
    Truncated = 5,

    /// <summary>An octet that does not match the grammar.</summary>
    Malformed = 6,

    /// <summary>A value, read or computed, is above 2^64 - 1.</summary>
    TooLarge = 7,

    /// <summary>Text data that is not well-formed UTF-8.</summary>
    InvalidText = 8,
}

/// <summary>A stream that is not well-formed: the specification's code and
/// offset of its first violated requirement.</summary>
public sealed class DotsException : IOException
{
    /// <summary>Creates the error.</summary>
    /// <param name="code">The code.</param>
    /// <param name="offset">The offset in the stream.</param>
    public DotsException(DotsErrorCode code, long offset)
        : base($"{code} at offset {offset}")
    {
        Code = code;
        Offset = offset;
    }

    /// <summary>What kind of failure it is.</summary>
    public DotsErrorCode Code { get; }

    /// <summary>The number of octets in the stream before the failure.</summary>
    public long Offset { get; }
}

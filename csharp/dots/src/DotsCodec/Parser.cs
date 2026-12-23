// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;
using System.Collections.Generic;

namespace Dots;

/// <summary>Checks a stream octet by octet, and builds its header and
/// events. It holds one run at most.</summary>
internal sealed class Parser
{
    private enum State
    {
        Fourcc,
        Major,
        Minor,
        Update,
        Columns,
        Rows,
        FrameRate,
        FrameStart,
        Runs,
        X,
        Y,
        Count,
        BlockData,
        Ended,
    }

    private static ReadOnlySpan<byte> Fourcc => "dots"u8;

    private static readonly Clear Clear = new();
    private static readonly EndOfFrame EndOfFrame = new();

    private readonly List<byte> _data = []; // of the run being read
    private State _state = State.Fourcc;
    private long _offset;
    private int _fourccIndex;
    private Leb128 _leb128;
    private ulong _minor;
    private ulong _update;
    private ulong _columns;
    private ulong _rows;
    private ulong _x;
    private ulong _y;
    private ulong _dataLeft;
    private ulong _cellsLeft;

    /// <summary>The header, once read.</summary>
    public Header? Header { get; private set; }

    /// <summary>Whether <c>end-of-stream</c> was read.</summary>
    public bool Ended => _state == State.Ended;

    /// <summary>Parses the next octet of the stream, up to
    /// <c>end-of-stream</c>.</summary>
    /// <param name="octet">The octet.</param>
    /// <returns>The event that ends at it, if any.</returns>
    /// <exception cref="DotsException">The stream is not well-formed.</exception>
    public Event? Feed(byte octet)
    {
        Event? result = Octet(octet);

        ++_offset;
        return result;
    }

    /// <summary>The error of a stream that ends here, before
    /// <c>end-of-stream</c>.</summary>
    /// <returns>The error.</returns>
    public DotsException CutShort() =>
        new(DotsErrorCode.Truncated, _offset);

    private Event? Octet(byte octet)
    {
        switch (_state)
        {
            case State.Fourcc:
                if (octet != Fourcc[_fourccIndex])
                {
                    throw new DotsException(DotsErrorCode.Malformed, _offset);
                }
                ++_fourccIndex;
                if (_fourccIndex == Fourcc.Length)
                {
                    _state = State.Major;
                }
                return null;
            case State.FrameStart:
                if (octet == 0xFF)
                {
                    _state = State.Ended;
                    return null;
                }
                _state = State.Runs;
                if (octet == 0x01)
                {
                    return Clear;
                }
                return Octet(octet);
            case State.Runs:
                if (octet == 0xFE)
                {
                    _state = State.FrameStart;
                    return EndOfFrame;
                }
                return StartRun(octet);
            case State.BlockData:
                return BlockOctet(octet);
            default:
                return _leb128.Add(octet, _offset) ? Value(_leb128.Value, _leb128.Offset) : null;
        }
    }

    private Event? Value(ulong value, long offset)
    {
        switch (_state)
        {
            case State.Major:
                if (value != 0)
                {
                    throw new DotsException(DotsErrorCode.UnsupportedVersion, offset);
                }
                _state = State.Minor;
                break;
            case State.Minor:
                if (value != 3)
                {
                    throw new DotsException(DotsErrorCode.UnsupportedVersion, offset);
                }
                _minor = value;
                _state = State.Update;
                break;
            case State.Update:
                _update = value;
                _state = State.Columns;
                break;
            case State.Columns:
                if (value == 0)
                {
                    throw new DotsException(DotsErrorCode.InvalidValue, offset);
                }
                _columns = value;
                _state = State.Rows;
                break;
            case State.Rows:
                if (value == 0)
                {
                    throw new DotsException(DotsErrorCode.InvalidValue, offset);
                }
                if (value > ulong.MaxValue / _columns)
                {
                    throw new DotsException(DotsErrorCode.TooLarge, offset);
                }
                _rows = value;
                _state = State.FrameRate;
                break;
            case State.FrameRate:
                Header = new Header
                {
                    Columns = _columns,
                    Rows = _rows,
                    FrameRate = value,
                    Version = new DotsVersion(0, _minor, _update),
                };
                _state = State.FrameStart;
                break;
            case State.X:
                if (value >= _columns)
                {
                    throw new DotsException(DotsErrorCode.OutsideGrid, offset);
                }
                _x = value;
                _cellsLeft = _columns - value;
                _state = State.Y;
                break;
            case State.Y:
                if (value >= _rows)
                {
                    throw new DotsException(DotsErrorCode.OutsideGrid, offset);
                }
                _y = value;
                _state = State.Count;
                break;
            case State.Count:
                _dataLeft = value;
                if (value == 0)
                {
                    return EndRun();
                }
                _state = State.BlockData;
                break;
        }
        return null;
    }

    private Event? StartRun(byte octet)
    {
        if (octet != 0x02)
        {
            throw new DotsException(DotsErrorCode.Malformed, _offset);
        }
        _state = State.X;
        return null;
    }

    private Event? BlockOctet(byte octet)
    {
        if (_cellsLeft == 0)
        {
            throw new DotsException(DotsErrorCode.OutsideGrid, _offset);
        }
        --_cellsLeft;
        _data.Add(octet);
        --_dataLeft;
        return _dataLeft == 0 ? EndRun() : null;
    }

    private Run EndRun()
    {
        Position position = new(_x, _y);
        Run run = new(position, [.. _data]);

        _state = State.Runs;
        _data.Clear();
        return run;
    }

    /// <summary>Reads a leb128, one octet at a time (INT-1, INT-2).</summary>
    private struct Leb128
    {
        private int _shift;
        private bool _tooLarge;

        public ulong Value { get; private set; }

        public long Offset { get; private set; }

        /// <summary>Adds an octet. A value above 2^64 - 1 is known only at
        /// the last octet: before it, a 0x00 tail or the end of the stream
        /// makes the octets no leb128 at all.</summary>
        /// <returns>Whether the leb128 is complete.</returns>
        public bool Add(byte octet, long offset)
        {
            ulong bits = (ulong)(octet & 0x7F);

            if (_shift == 0)
            {
                Offset = offset;
                Value = 0;
                _tooLarge = false;
            }
            if (_shift < 64)
            {
                _tooLarge |= _shift == 63 && bits > 1;
                Value |= bits << _shift;
            }
            else
            {
                _tooLarge |= bits != 0;
            }
            if ((octet & 0x80) != 0)
            {
                _shift = Math.Min(_shift + 7, 64);
                return false;
            }

            bool tail = _shift != 0;

            _shift = 0;
            if (octet == 0 && tail)
            {
                throw new DotsException(DotsErrorCode.Malformed, offset);
            }
            if (_tooLarge)
            {
                throw new DotsException(DotsErrorCode.TooLarge, Offset);
            }
            return true;
        }
    }
}

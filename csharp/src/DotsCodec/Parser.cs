// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;
using System.Buffers;
using System.Collections.Immutable;
using System.Text;

namespace Dots;

/// <summary>What a call of <see cref="Parser.Parse"/> completed.</summary>
internal enum ParseEvent
{
    None,
    Header,
    Frame,
    End,
}

/// <summary>Checks a stream octet by octet, in pieces of any size, and
/// builds its header and frames.</summary>
internal sealed class Parser
{
    private enum State
    {
        Fourcc,
        Major,
        Minor,
        Update,
        Flags,
        Columns,
        Rows,
        FrameRate,
        FrameStart,
        BlockLayer,
        TextLayer,
        X,
        Y,
        Count,
        BlockData,
        TextData,
        Ended,
    }

    private static ReadOnlySpan<byte> Fourcc => "dots"u8;

    private readonly ArrayBufferWriter<byte> _data = new();
    private readonly ImmutableArray<BlockRun>.Builder _blocks = ImmutableArray.CreateBuilder<BlockRun>();
    private readonly ImmutableArray<TextRun>.Builder _texts = ImmutableArray.CreateBuilder<TextRun>();
    private State _state = State.Fourcc;
    private long _offset;
    private int _fourccIndex;
    private Leb128 _leb128;
    private Utf8 _utf8;
    private ulong _minor;
    private ulong _update;
    private ulong _flags;
    private ulong _columns;
    private ulong _rows;
    private bool _inText;
    private bool _clear;
    private ulong _x;
    private ulong _y;
    private ulong _dataLeft;
    private ulong _cellsLeft;

    /// <summary>The header, once <see cref="ParseEvent.Header"/> was returned.</summary>
    public Header? Header { get; private set; }

    /// <summary>The frame of the last <see cref="ParseEvent.Frame"/>.</summary>
    public Frame? Frame { get; private set; }

    /// <summary>Parses <paramref name="data"/> up to the first event it
    /// completes.</summary>
    /// <param name="data">The next octets of the stream.</param>
    /// <param name="consumed">How many of them were parsed.</param>
    /// <returns>The event, or <see cref="ParseEvent.None"/> once all of
    /// <paramref name="data"/> is parsed.</returns>
    /// <exception cref="DotsException">The stream is not well-formed.</exception>
    public ParseEvent Parse(ReadOnlySpan<byte> data, out int consumed)
    {
        int used = 0;

        if (_state == State.Ended)
        {
            throw new InvalidOperationException("The stream has ended.");
        }

        while (used < data.Length)
        {
            ParseEvent result;

            if (_state == State.BlockData)
            {
                used += TakeBlocks(data[used..]);
                result = _dataLeft == 0 ? EndRun() : ParseEvent.None;
            }
            else
            {
                byte octet = data[used];

                ++used;
                result = Octet(octet);
                ++_offset;
            }
            if (result != ParseEvent.None)
            {
                consumed = used;
                return result;
            }
        }
        consumed = used;
        return ParseEvent.None;
    }

    /// <summary>Ends the stream: no octets follow.</summary>
    /// <exception cref="DotsException">The stream is truncated.</exception>
    public void EndOfStream()
    {
        if (_state != State.Ended)
        {
            throw new DotsException(DotsErrorCode.Truncated, _offset);
        }
    }

    private ParseEvent Octet(byte octet)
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
                return ParseEvent.None;
            case State.FrameStart:
                if (octet == 0xFF)
                {
                    _state = State.Ended;
                    return ParseEvent.End;
                }
                _state = State.BlockLayer;
                _clear = octet == 0x01;
                if (_clear)
                {
                    return ParseEvent.None;
                }
                return Octet(octet);
            case State.BlockLayer:
                if (octet == 0xFE)
                {
                    _state = State.TextLayer;
                    return ParseEvent.None;
                }
                return StartRun(octet, false);
            case State.TextLayer:
                if (octet == 0xFD)
                {
                    return EndFrame();
                }
                return StartRun(octet, true);
            case State.TextData:
                return TextOctet(octet);
            default:
                return _leb128.Add(octet, _offset) ? Value(_leb128.Value, _leb128.Offset) : ParseEvent.None;
        }
    }

    private ParseEvent Value(ulong value, long offset)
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
                if (value != 2)
                {
                    throw new DotsException(DotsErrorCode.UnsupportedVersion, offset);
                }
                _minor = value;
                _state = State.Update;
                break;
            case State.Update:
                _update = value;
                _state = State.Flags;
                break;
            case State.Flags:
                if (value > 1)
                {
                    throw new DotsException(DotsErrorCode.InvalidValue, offset);
                }
                _flags = value;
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
                    ContainsText = _flags == 1,
                    Version = new DotsVersion(0, _minor, _update),
                };
                _state = State.FrameStart;
                return ParseEvent.Header;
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
                _state = _inText ? State.TextData : State.BlockData;
                break;
        }
        return ParseEvent.None;
    }

    private ParseEvent StartRun(byte octet, bool inText)
    {
        if (octet != 0x02)
        {
            throw new DotsException(DotsErrorCode.Malformed, _offset);
        }
        if (inText && _flags == 0)
        {
            throw new DotsException(DotsErrorCode.UnexpectedText, _offset);
        }
        _inText = inText;
        _state = State.X;
        return ParseEvent.None;
    }

    private int TakeBlocks(ReadOnlySpan<byte> data)
    {
        if (_cellsLeft == 0)
        {
            throw new DotsException(DotsErrorCode.OutsideGrid, _offset);
        }

        int size = (int)Math.Min((ulong)data.Length, Math.Min(_dataLeft, _cellsLeft));

        _data.Write(data[..size]);
        _offset += size;
        _dataLeft -= (ulong)size;
        _cellsLeft -= (ulong)size;
        return size;
    }

    private ParseEvent TextOctet(byte octet)
    {
        if (_utf8.Add(octet, _offset))
        {
            if (_cellsLeft == 0)
            {
                throw new DotsException(DotsErrorCode.OutsideGrid, _utf8.Start);
            }
            --_cellsLeft;
        }
        _data.Write([octet]);
        --_dataLeft;
        if (_dataLeft != 0)
        {
            return ParseEvent.None;
        }
        if (!_utf8.Complete)
        {
            throw new DotsException(DotsErrorCode.InvalidText, _utf8.Start);
        }
        return EndRun();
    }

    private ParseEvent EndRun()
    {
        Position position = new(_x, _y);

        if (_inText)
        {
            _texts.Add(new TextRun(position, Encoding.UTF8.GetString(_data.WrittenSpan)));
            _state = State.TextLayer;
        }
        else
        {
            _blocks.Add(new BlockRun(position, [.. _data.WrittenSpan]));
            _state = State.BlockLayer;
        }
        _data.ResetWrittenCount();
        return ParseEvent.None;
    }

    private ParseEvent EndFrame()
    {
        Frame = new Frame(_clear, _blocks.DrainToImmutable(), _texts.DrainToImmutable());
        _state = State.FrameStart;
        return ParseEvent.Frame;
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

    /// <summary>Checks UTF-8 as RFC 3629 defines it, one octet at a time.</summary>
    private struct Utf8
    {
        private int _left;
        private byte _low;
        private byte _high;

        /// <summary>The offset of the first octet of the current sequence.</summary>
        public long Start { get; private set; }

        /// <summary>Whether no sequence is open.</summary>
        public readonly bool Complete => _left == 0;

        /// <summary>Adds an octet.</summary>
        /// <returns>Whether it completes a character.</returns>
        public bool Add(byte octet, long offset)
        {
            if (_left == 0)
            {
                Start = offset;
                (_left, _low, _high) = octet switch
                {
                    < 0x80 => (0, (byte)0, (byte)0),
                    >= 0xC2 and <= 0xDF => (1, (byte)0x80, (byte)0xBF),
                    0xE0 => (2, (byte)0xA0, (byte)0xBF),
                    0xED => (2, (byte)0x80, (byte)0x9F),
                    >= 0xE1 and <= 0xEF => (2, (byte)0x80, (byte)0xBF),
                    0xF0 => (3, (byte)0x90, (byte)0xBF),
                    >= 0xF1 and <= 0xF3 => (3, (byte)0x80, (byte)0xBF),
                    0xF4 => (3, (byte)0x80, (byte)0x8F),
                    _ => throw new DotsException(DotsErrorCode.InvalidText, offset),
                };
                return _left == 0;
            }
            if (octet < _low || octet > _high)
            {
                throw new DotsException(DotsErrorCode.InvalidText, Start);
            }
            _low = 0x80;
            _high = 0xBF;
            --_left;
            return _left == 0;
        }
    }
}

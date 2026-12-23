// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;
using System.Collections.Immutable;
using System.IO;
using System.Text;

namespace Dtan;

/// <summary>Writes a stream: its header, then its events, and
/// <c>end-of-stream</c> on <see cref="Complete"/>.</summary>
/// <remarks>It writes only well-formed streams. Disposing it without
/// <see cref="Complete"/> leaves the stream without <c>end-of-stream</c>.
/// After a failure of the <see cref="Stream"/>, the writer can't be used. The
/// writer gives the stream one octet at a time and buffers nothing: a stream
/// that is slow to write by octets, such as a network one, goes in a
/// <see cref="BufferedStream"/>; a <see cref="FileStream"/> needs none.</remarks>
public sealed class DtanWriter : IDisposable
{
    private readonly Stream _stream;
    private readonly bool _leaveOpen;
    private bool _inFrame;
    private bool _inText;
    private bool _completed;
    private bool _broken;
    private bool _disposed;

    private DtanWriter(Stream stream, Header header, bool leaveOpen)
    {
        ArgumentNullException.ThrowIfNull(stream);
        Rules.CheckHeader(header);
        _stream = stream;
        Header = header;
        _leaveOpen = leaveOpen;
    }

    /// <summary>The header of the stream.</summary>
    public Header Header { get; }

    /// <summary>Creates a writer and writes the header.</summary>
    /// <param name="stream">The stream to write.</param>
    /// <param name="header">The header.</param>
    /// <param name="leaveOpen">Whether disposing the writer leaves
    /// <paramref name="stream"/> open.</param>
    /// <returns>The writer.</returns>
    /// <exception cref="ArgumentException">The header is not valid.</exception>
    public static DtanWriter Create(Stream stream, Header header, bool leaveOpen = false)
    {
        DtanWriter writer = new(stream, header, leaveOpen);

        writer.WriteHeader();
        return writer;
    }

    /// <summary>Writes an event. In a frame come a <see cref="Clear"/>, if
    /// any, its block runs, its text runs, then an
    /// <see cref="EndOfFrame"/>.</summary>
    /// <param name="item">The event.</param>
    /// <exception cref="ArgumentException">The run would make the stream
    /// ill-formed. Nothing is written, and the writer stays usable.</exception>
    /// <exception cref="InvalidOperationException">The event is out of
    /// order. Nothing is written, and the writer stays usable.</exception>
    public void Write(Event item)
    {
        bool endsBlocks = Accept(item);

        _broken = true; // unless all is written
        if (endsBlocks)
        {
            _stream.WriteByte(0xFE);
        }
        switch (item)
        {
            case Clear:
                _stream.WriteByte(0x01);
                break;
            case BlockRun run:
                ImmutableArray<byte> blocks = Rules.Blocks(run);

                StartRun(run.Position, blocks.Length);
                foreach (byte block in blocks)
                {
                    _stream.WriteByte(block);
                }
                break;
            case TextRun run:
                int size = Encoding.UTF8.GetByteCount(run.Text);

                StartRun(run.Position, size);
                foreach (Rune character in run.Text.EnumerateRunes())
                {
                    Utf8(character);
                }
                break;
            case EndOfFrame:
                _stream.WriteByte(0xFD);
                break;
        }
        _broken = false;
    }

    /// <summary>Writes <c>end-of-stream</c> and flushes the stream. Nothing
    /// can be written after it.</summary>
    /// <exception cref="InvalidOperationException">The last frame has no
    /// <see cref="EndOfFrame"/>.</exception>
    public void Complete()
    {
        Ready();
        if (_inFrame)
        {
            throw new InvalidOperationException("The last frame has no EndOfFrame.");
        }
        _completed = true;
        _stream.WriteByte(0xFF);
        _stream.Flush();
    }

    /// <summary>Disposes the writer, and its stream unless it was created
    /// with <c>leaveOpen</c>. It does not write <c>end-of-stream</c>.</summary>
    public void Dispose()
    {
        if (!_disposed && !_leaveOpen)
        {
            _stream.Dispose();
        }
        _disposed = true;
    }

    private void Ready()
    {
        ObjectDisposedException.ThrowIf(_disposed, this);
        if (_completed)
        {
            throw new InvalidOperationException("The stream is complete.");
        }
        if (_broken)
        {
            throw new InvalidOperationException("An earlier write to the stream failed.");
        }
    }

    private void WriteHeader()
    {
        foreach (char letter in "dtan")
        {
            _stream.WriteByte((byte)letter);
        }
        Leb128(Header.Version.Major);
        Leb128(Header.Version.Minor);
        Leb128(Header.Version.Update);
        Leb128(Header.Columns);
        Leb128(Header.Rows);
        Leb128(Header.FrameRate);
    }

    /// <summary>Checks an event.</summary>
    /// <returns>Whether <c>end-of-blocks</c> comes before it.</returns>
    private bool Accept(Event item)
    {
        ArgumentNullException.ThrowIfNull(item);
        Ready();
        if (item is Clear && _inFrame)
        {
            throw new InvalidOperationException("A Clear comes first in its frame.");
        }
        if (item is BlockRun && _inText)
        {
            throw new InvalidOperationException("Block runs come before text runs.");
        }
        Rules.CheckEvent(Header, item);

        bool endsBlocks = !_inText && item is TextRun or EndOfFrame;

        _inFrame = item is not EndOfFrame;
        _inText = item is TextRun;
        return endsBlocks;
    }

    private void StartRun(Position position, int count)
    {
        _stream.WriteByte(0x02);
        Leb128(position.X);
        Leb128(position.Y);
        Leb128((ulong)count);
    }

    private void Leb128(ulong value)
    {
        while (value > 0x7F)
        {
            _stream.WriteByte((byte)(value | 0x80));
            value >>= 7;
        }
        _stream.WriteByte((byte)value);
    }

    private void Utf8(Rune character)
    {
        int value = character.Value;
        int left = character.Utf8SequenceLength - 1;
        // The first of several octets starts with as many ones as there are octets.
        int first = left == 0 ? value : 0xFF00 >> (left + 1) | value >> (6 * left);

        _stream.WriteByte((byte)first);
        while (left > 0)
        {
            --left;
            _stream.WriteByte((byte)(0x80 | value >> (6 * left) & 0x3F));
        }
    }
}

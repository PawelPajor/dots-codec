// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;
using System.Buffers;
using System.IO;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace Dots;

/// <summary>Writes a stream: its header, then its frames, and
/// <c>end-of-stream</c> on <see cref="Complete"/>.</summary>
/// <remarks>It writes only well-formed streams. Disposing it without
/// <see cref="Complete"/> leaves the stream without <c>end-of-stream</c>.
/// After a failure of the <see cref="Stream"/>, the writer can't be used.</remarks>
public sealed class DotsWriter : IDisposable, IAsyncDisposable
{
    private readonly ArrayBufferWriter<byte> _buffer = new();
    private readonly Stream _stream;
    private readonly bool _leaveOpen;
    private bool _completed;
    private bool _broken;
    private bool _disposed;

    private DotsWriter(Stream stream, Header header, bool leaveOpen)
    {
        ArgumentNullException.ThrowIfNull(stream);
        Rules.CheckHeader(header);
        _stream = stream;
        Header = header;
        _leaveOpen = leaveOpen;
        _buffer.Write("dots"u8);
        Leb128(header.Version.Major);
        Leb128(header.Version.Minor);
        Leb128(header.Version.Update);
        Leb128(header.ContainsText ? 1UL : 0UL);
        Leb128(header.Columns);
        Leb128(header.Rows);
        Leb128(header.FrameRate);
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
    public static DotsWriter Create(Stream stream, Header header, bool leaveOpen = false)
    {
        DotsWriter writer = new(stream, header, leaveOpen);

        writer.Flush();
        return writer;
    }

    /// <summary>Creates a writer and writes the header.</summary>
    /// <param name="stream">The stream to write.</param>
    /// <param name="header">The header.</param>
    /// <param name="leaveOpen">Whether disposing the writer leaves
    /// <paramref name="stream"/> open.</param>
    /// <param name="cancellationToken">Cancels the writing.</param>
    /// <returns>The writer.</returns>
    /// <exception cref="ArgumentException">The header is not valid.</exception>
    public static async Task<DotsWriter> CreateAsync(
        Stream stream, Header header, bool leaveOpen = false, CancellationToken cancellationToken = default)
    {
        DotsWriter writer = new(stream, header, leaveOpen);

        await writer.FlushAsync(cancellationToken).ConfigureAwait(false);
        return writer;
    }

    /// <summary>Writes a frame.</summary>
    /// <param name="frame">The frame.</param>
    /// <exception cref="ArgumentException">The frame would make the stream
    /// ill-formed. Nothing is written, and the writer stays usable.</exception>
    public void Write(Frame frame)
    {
        Encode(frame);
        Flush();
    }

    /// <summary>Writes a frame.</summary>
    /// <param name="frame">The frame.</param>
    /// <param name="cancellationToken">Cancels the writing.</param>
    /// <returns>The writing.</returns>
    /// <exception cref="ArgumentException">The frame would make the stream
    /// ill-formed. Nothing is written, and the writer stays usable.</exception>
    public ValueTask WriteAsync(Frame frame, CancellationToken cancellationToken = default)
    {
        Encode(frame);
        return FlushAsync(cancellationToken);
    }

    /// <summary>Writes <c>end-of-stream</c> and flushes the stream. Nothing
    /// can be written after it.</summary>
    public void Complete()
    {
        Ready();
        Octet(0xFF);
        _completed = true;
        Flush();
        _stream.Flush();
    }

    /// <summary>Writes <c>end-of-stream</c> and flushes the stream. Nothing
    /// can be written after it.</summary>
    /// <param name="cancellationToken">Cancels the writing.</param>
    /// <returns>The writing.</returns>
    public async ValueTask CompleteAsync(CancellationToken cancellationToken = default)
    {
        Ready();
        Octet(0xFF);
        _completed = true;
        await FlushAsync(cancellationToken).ConfigureAwait(false);
        await _stream.FlushAsync(cancellationToken).ConfigureAwait(false);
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

    /// <summary>Disposes the writer, and its stream unless it was created
    /// with <c>leaveOpen</c>. It does not write <c>end-of-stream</c>.</summary>
    /// <returns>The disposal.</returns>
    public async ValueTask DisposeAsync()
    {
        if (!_disposed && !_leaveOpen)
        {
            await _stream.DisposeAsync().ConfigureAwait(false);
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

    private void Encode(Frame frame)
    {
        Ready();
        Rules.CheckFrame(Header, frame);
        if (frame.Clear)
        {
            Octet(0x01);
        }
        foreach (BlockRun run in Rules.Runs(frame.Blocks))
        {
            ReadOnlySpan<byte> blocks = Rules.Blocks(run);

            Run(run.Position, (ulong)blocks.Length);
            _buffer.Write(blocks);
        }
        Octet(0xFE);
        foreach (TextRun run in Rules.Runs(frame.Texts))
        {
            int size = Encoding.UTF8.GetByteCount(run.Text);

            Run(run.Position, (ulong)size);
            _buffer.Advance(Encoding.UTF8.GetBytes(run.Text, _buffer.GetSpan(size)));
        }
        Octet(0xFD);
    }

    private void Run(Position position, ulong count)
    {
        Octet(0x02);
        Leb128(position.X);
        Leb128(position.Y);
        Leb128(count);
    }

    private void Octet(byte octet)
    {
        _buffer.GetSpan(1)[0] = octet;
        _buffer.Advance(1);
    }

    private void Leb128(ulong value)
    {
        while (value > 0x7F)
        {
            Octet((byte)(value | 0x80));
            value >>= 7;
        }
        Octet((byte)value);
    }

    private void Flush()
    {
        _broken = true;
        _stream.Write(_buffer.WrittenSpan);
        _buffer.ResetWrittenCount();
        _broken = false;
    }

    private async ValueTask FlushAsync(CancellationToken cancellationToken)
    {
        _broken = true;
        await _stream.WriteAsync(_buffer.WrittenMemory, cancellationToken).ConfigureAwait(false);
        _buffer.ResetWrittenCount();
        _broken = false;
    }
}

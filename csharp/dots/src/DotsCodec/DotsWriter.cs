// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;
using System.Collections.Immutable;
using System.IO;
using System.Threading;
using System.Threading.Tasks;

namespace Dots;

/// <summary>Writes a stream: its header, then its events, and
/// <c>end-of-stream</c> on <see cref="Complete"/>.</summary>
/// <remarks>It writes only well-formed streams. Disposing it without
/// <see cref="Complete"/> leaves the stream without <c>end-of-stream</c>.
/// After a failure of the <see cref="Stream"/>, the writer can't be used. The
/// writer gives the stream one octet at a time and buffers nothing: a stream
/// that is slow to write by octets, such as a network one, goes in a
/// <see cref="BufferedStream"/>; a <see cref="FileStream"/> needs none.</remarks>
public sealed class DotsWriter : IDisposable, IAsyncDisposable
{
    private readonly byte[] _octet = new byte[1]; // Stream has no WriteByteAsync
    private readonly Stream _stream;
    private readonly bool _leaveOpen;
    private bool _inFrame;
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

        writer.Encode(header, false, default).GetAwaiter().GetResult();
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

        await writer.Encode(header, true, cancellationToken).ConfigureAwait(false);
        return writer;
    }

    /// <summary>Writes an event. In a frame come a <see cref="Clear"/>, if
    /// any, its runs, then an
    /// <see cref="EndOfFrame"/>.</summary>
    /// <param name="item">The event.</param>
    /// <exception cref="ArgumentException">The run would make the stream
    /// ill-formed. Nothing is written, and the writer stays usable.</exception>
    /// <exception cref="InvalidOperationException">The event is out of
    /// order. Nothing is written, and the writer stays usable.</exception>
    public void Write(Event item) => Encode(item, false, default).GetAwaiter().GetResult();

    /// <summary>Writes an event, as <see cref="Write"/> does.</summary>
    /// <param name="item">The event.</param>
    /// <param name="cancellationToken">Cancels the writing.</param>
    /// <returns>The writing.</returns>
    /// <exception cref="ArgumentException">The run would make the stream
    /// ill-formed. Nothing is written, and the writer stays usable.</exception>
    /// <exception cref="InvalidOperationException">The event is out of
    /// order. Nothing is written, and the writer stays usable.</exception>
    public ValueTask WriteAsync(Event item, CancellationToken cancellationToken = default) =>
        Encode(item, true, cancellationToken);

    /// <summary>Writes <c>end-of-stream</c> and flushes the stream. Nothing
    /// can be written after it.</summary>
    /// <exception cref="InvalidOperationException">The last frame has no
    /// <see cref="EndOfFrame"/>.</exception>
    public void Complete()
    {
        EncodeEnd(false, default).GetAwaiter().GetResult();
        _stream.Flush();
    }

    /// <summary>Writes <c>end-of-stream</c> and flushes the stream. Nothing
    /// can be written after it.</summary>
    /// <param name="cancellationToken">Cancels the writing.</param>
    /// <returns>The writing.</returns>
    /// <exception cref="InvalidOperationException">The last frame has no
    /// <see cref="EndOfFrame"/>.</exception>
    public async ValueTask CompleteAsync(CancellationToken cancellationToken = default)
    {
        await EncodeEnd(true, cancellationToken).ConfigureAwait(false);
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

    // One code for both ways of writing: without `async`, each step below
    // is complete when it returns.

    private async ValueTask Encode(Header header, bool async, CancellationToken cancellationToken)
    {
        foreach (char letter in "dots")
        {
            await Put((byte)letter, async, cancellationToken).ConfigureAwait(false);
        }
        await Leb128(header.Version.Major, async, cancellationToken).ConfigureAwait(false);
        await Leb128(header.Version.Minor, async, cancellationToken).ConfigureAwait(false);
        await Leb128(header.Version.Update, async, cancellationToken).ConfigureAwait(false);
        await Leb128(header.Columns, async, cancellationToken).ConfigureAwait(false);
        await Leb128(header.Rows, async, cancellationToken).ConfigureAwait(false);
        await Leb128(header.FrameRate, async, cancellationToken).ConfigureAwait(false);
    }

    private async ValueTask Encode(Event item, bool async, CancellationToken cancellationToken)
    {
        Accept(item);

        _broken = true; // unless all is written
        switch (item)
        {
            case Clear:
                await Put(0x01, async, cancellationToken).ConfigureAwait(false);
                break;
            case Run run:
                ImmutableArray<byte> blocks = Rules.Blocks(run);

                await StartRun(run.Position, blocks.Length, async, cancellationToken).ConfigureAwait(false);
                foreach (byte block in blocks)
                {
                    await Put(block, async, cancellationToken).ConfigureAwait(false);
                }
                break;
            case EndOfFrame:
                await Put(0xFE, async, cancellationToken).ConfigureAwait(false);
                break;
        }
        _broken = false;
    }

    private async ValueTask EncodeEnd(bool async, CancellationToken cancellationToken)
    {
        Ready();
        if (_inFrame)
        {
            throw new InvalidOperationException("The last frame has no EndOfFrame.");
        }
        _completed = true;
        await Put(0xFF, async, cancellationToken).ConfigureAwait(false);
    }

    /// <summary>Checks an event.</summary>
    private void Accept(Event item)
    {
        ArgumentNullException.ThrowIfNull(item);
        Ready();
        if (item is Clear && _inFrame)
        {
            throw new InvalidOperationException("A Clear comes first in its frame.");
        }
        Rules.CheckEvent(Header, item);
        _inFrame = item is not EndOfFrame;
    }

    private async ValueTask StartRun(Position position, int count, bool async, CancellationToken cancellationToken)
    {
        await Put(0x02, async, cancellationToken).ConfigureAwait(false);
        await Leb128(position.X, async, cancellationToken).ConfigureAwait(false);
        await Leb128(position.Y, async, cancellationToken).ConfigureAwait(false);
        await Leb128((ulong)count, async, cancellationToken).ConfigureAwait(false);
    }

    private async ValueTask Leb128(ulong value, bool async, CancellationToken cancellationToken)
    {
        while (value > 0x7F)
        {
            await Put((byte)(value | 0x80), async, cancellationToken).ConfigureAwait(false);
            value >>= 7;
        }
        await Put((byte)value, async, cancellationToken).ConfigureAwait(false);
    }

    private ValueTask Put(byte octet, bool async, CancellationToken cancellationToken)
    {
        if (async)
        {
            _octet[0] = octet;
            return _stream.WriteAsync(_octet, cancellationToken);
        }
        _stream.WriteByte(octet);
        return ValueTask.CompletedTask;
    }
}

// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.CompilerServices;
using System.Threading;
using System.Threading.Tasks;

namespace Dtan;

/// <summary>Reads a stream: its header, then its events, one at a time.</summary>
/// <remarks>Every stream that is not well-formed throws a
/// <see cref="DtanException"/>. The reader takes one octet at a time from the
/// <see cref="Stream"/>, none after <c>end-of-stream</c>, and buffers
/// nothing: it holds one run at most. A stream that is slow to read by
/// octets, such as a network one, goes in a <see cref="BufferedStream"/>;
/// a <see cref="FileStream"/> needs none.</remarks>
public sealed class DtanReader : IDisposable, IAsyncDisposable
{
    private readonly Parser _parser = new();
    private readonly byte[] _octet = new byte[1]; // Stream has no ReadByteAsync
    private readonly Stream _stream;
    private readonly bool _leaveOpen;
    private bool _read;
    private bool _disposed;

    private DtanReader(Stream stream, bool leaveOpen)
    {
        ArgumentNullException.ThrowIfNull(stream);
        _stream = stream;
        _leaveOpen = leaveOpen;
    }

    /// <summary>The header of the stream.</summary>
    public Header Header => _parser.Header!;

    /// <summary>Creates a reader and reads the header.</summary>
    /// <param name="stream">The stream to read.</param>
    /// <param name="leaveOpen">Whether disposing the reader leaves
    /// <paramref name="stream"/> open.</param>
    /// <returns>The reader.</returns>
    /// <exception cref="DtanException">The header is not well-formed.</exception>
    public static DtanReader Open(Stream stream, bool leaveOpen = false)
    {
        DtanReader reader = new(stream, leaveOpen);

        try
        {
            while (reader._parser.Header is null)
            {
                reader.Next();
            }
        }
        catch
        {
            reader.Dispose();
            throw;
        }
        return reader;
    }

    /// <summary>Creates a reader and reads the header.</summary>
    /// <param name="stream">The stream to read.</param>
    /// <param name="leaveOpen">Whether disposing the reader leaves
    /// <paramref name="stream"/> open.</param>
    /// <param name="cancellationToken">Cancels the reading.</param>
    /// <returns>The reader.</returns>
    /// <exception cref="DtanException">The header is not well-formed.</exception>
    public static async Task<DtanReader> OpenAsync(
        Stream stream, bool leaveOpen = false, CancellationToken cancellationToken = default)
    {
        DtanReader reader = new(stream, leaveOpen);

        try
        {
            while (reader._parser.Header is null)
            {
                await reader.NextAsync(cancellationToken).ConfigureAwait(false);
            }
        }
        catch
        {
            await reader.DisposeAsync().ConfigureAwait(false);
            throw;
        }
        return reader;
    }

    /// <summary>Reads the events, up to <c>end-of-stream</c>. They can be
    /// gone through once.</summary>
    /// <returns>The events.</returns>
    /// <exception cref="InvalidOperationException">The events were already
    /// asked for.</exception>
    public IEnumerable<Event> ReadEvents()
    {
        Claim();
        return Events();
    }

    /// <summary>Reads the events, up to <c>end-of-stream</c>. They can be
    /// gone through once.</summary>
    /// <param name="cancellationToken">Cancels the reading.</param>
    /// <returns>The events.</returns>
    /// <exception cref="InvalidOperationException">The events were already
    /// asked for.</exception>
    public IAsyncEnumerable<Event> ReadEventsAsync(CancellationToken cancellationToken = default)
    {
        Claim();
        return EventsAsync(cancellationToken);
    }

    /// <summary>Disposes the reader, and its stream unless it was opened
    /// with <c>leaveOpen</c>.</summary>
    public void Dispose()
    {
        if (!_disposed && !_leaveOpen)
        {
            _stream.Dispose();
        }
        _disposed = true;
    }

    /// <summary>Disposes the reader, and its stream unless it was opened
    /// with <c>leaveOpen</c>.</summary>
    /// <returns>The disposal.</returns>
    public async ValueTask DisposeAsync()
    {
        if (!_disposed && !_leaveOpen)
        {
            await _stream.DisposeAsync().ConfigureAwait(false);
        }
        _disposed = true;
    }

    private void Claim()
    {
        ObjectDisposedException.ThrowIf(_disposed, this);
        if (_read)
        {
            throw new InvalidOperationException("The events can be read once.");
        }
        _read = true;
    }

    private IEnumerable<Event> Events()
    {
        while (!_parser.Ended)
        {
            if (Next() is Event item)
            {
                yield return item;
            }
        }
    }

    private async IAsyncEnumerable<Event> EventsAsync(
        [EnumeratorCancellation] CancellationToken cancellationToken)
    {
        while (!_parser.Ended)
        {
            if (await NextAsync(cancellationToken).ConfigureAwait(false) is Event item)
            {
                yield return item;
            }
        }
    }

    /// <summary>Reads an octet.</summary>
    /// <returns>The event that ends at it, if any.</returns>
    private Event? Next()
    {
        ObjectDisposedException.ThrowIf(_disposed, this);

        int octet = _stream.ReadByte();

        return octet >= 0 ? _parser.Feed((byte)octet) : throw _parser.CutShort();
    }

    /// <summary>Reads an octet.</summary>
    /// <returns>The event that ends at it, if any.</returns>
    private async ValueTask<Event?> NextAsync(CancellationToken cancellationToken)
    {
        ObjectDisposedException.ThrowIf(_disposed, this);

        int size = await _stream.ReadAsync(_octet, cancellationToken).ConfigureAwait(false);

        return size != 0 ? _parser.Feed(_octet[0]) : throw _parser.CutShort();
    }
}

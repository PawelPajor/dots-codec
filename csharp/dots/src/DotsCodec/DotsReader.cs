// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.CompilerServices;
using System.Threading;
using System.Threading.Tasks;

namespace Dots;

/// <summary>Reads a stream: its header, then its frames, one at a time.</summary>
/// <remarks>Every stream that is not well-formed throws a
/// <see cref="DotsException"/>. Octets after <c>end-of-stream</c> are
/// ignored, but may have been read from the <see cref="Stream"/>.</remarks>
public sealed class DotsReader : IDisposable, IAsyncDisposable
{
    private readonly Parser _parser = new();
    private readonly byte[] _buffer = new byte[16384];
    private readonly Stream _stream;
    private readonly bool _leaveOpen;
    private int _start;
    private int _end;
    private bool _read;
    private bool _disposed;

    private DotsReader(Stream stream, bool leaveOpen)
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
    /// <exception cref="DotsException">The header is not well-formed.</exception>
    public static DotsReader Open(Stream stream, bool leaveOpen = false)
    {
        DotsReader reader = new(stream, leaveOpen);

        try
        {
            reader.Next();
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
    /// <exception cref="DotsException">The header is not well-formed.</exception>
    public static async Task<DotsReader> OpenAsync(
        Stream stream, bool leaveOpen = false, CancellationToken cancellationToken = default)
    {
        DotsReader reader = new(stream, leaveOpen);

        try
        {
            await reader.NextAsync(cancellationToken).ConfigureAwait(false);
        }
        catch
        {
            await reader.DisposeAsync().ConfigureAwait(false);
            throw;
        }
        return reader;
    }

    /// <summary>Reads the frames, up to <c>end-of-stream</c>. They can be
    /// gone through once.</summary>
    /// <returns>The frames.</returns>
    /// <exception cref="InvalidOperationException">The frames were already
    /// asked for.</exception>
    public IEnumerable<Frame> ReadFrames()
    {
        Claim();
        return Frames();
    }

    /// <summary>Reads the frames, up to <c>end-of-stream</c>. They can be
    /// gone through once.</summary>
    /// <param name="cancellationToken">Cancels the reading.</param>
    /// <returns>The frames.</returns>
    /// <exception cref="InvalidOperationException">The frames were already
    /// asked for.</exception>
    public IAsyncEnumerable<Frame> ReadFramesAsync(CancellationToken cancellationToken = default)
    {
        Claim();
        return FramesAsync(cancellationToken);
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
            throw new InvalidOperationException("The frames can be read once.");
        }
        _read = true;
    }

    private IEnumerable<Frame> Frames()
    {
        while (Next() == ParseEvent.Frame)
        {
            yield return _parser.Frame!;
        }
    }

    private async IAsyncEnumerable<Frame> FramesAsync(
        [EnumeratorCancellation] CancellationToken cancellationToken)
    {
        while (await NextAsync(cancellationToken).ConfigureAwait(false) == ParseEvent.Frame)
        {
            yield return _parser.Frame!;
        }
    }

    private ParseEvent Next()
    {
        while (true)
        {
            ObjectDisposedException.ThrowIf(_disposed, this);
            if (_start == _end)
            {
                _start = 0;
                _end = _stream.Read(_buffer);
                if (_end == 0)
                {
                    _parser.EndOfStream();
                }
            }

            ParseEvent result = Parse();

            if (result != ParseEvent.None)
            {
                return result;
            }
        }
    }

    private async ValueTask<ParseEvent> NextAsync(CancellationToken cancellationToken)
    {
        while (true)
        {
            ObjectDisposedException.ThrowIf(_disposed, this);
            if (_start == _end)
            {
                _start = 0;
                _end = await _stream.ReadAsync(_buffer, cancellationToken).ConfigureAwait(false);
                if (_end == 0)
                {
                    _parser.EndOfStream();
                }
            }

            ParseEvent result = Parse();

            if (result != ParseEvent.None)
            {
                return result;
            }
        }
    }

    private ParseEvent Parse()
    {
        ParseEvent result = _parser.Parse(_buffer.AsSpan(_start, _end - _start), out int consumed);

        _start += consumed;
        return result;
    }
}

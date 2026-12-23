using System.Threading;
using System.Threading.Tasks;

namespace System.IO
{
    /// <summary>
    /// Provides a generic view of a sequence of bytes
    /// </summary>
    public abstract class Stream : MarshalByRefObject, IDisposable
    {
        public static readonly Stream Null = new NullStream();

        public abstract bool CanRead { get; }
        public abstract bool CanSeek { get; }
        public abstract bool CanWrite { get; }
        public abstract long Length { get; }
        public abstract long Position { get; set; }

        public virtual bool CanTimeout => false;
        public virtual int ReadTimeout
        {
            get
            {
                throw new InvalidOperationException("Timeouts are not supported on this stream.");
            }
            set
            {
                throw new InvalidOperationException("Timeouts are not supported on this stream.");
            }
        }

        public virtual int WriteTimeout
        {
            get
            {
                throw new InvalidOperationException("Timeouts are not supported on this stream.");
            }
            set
            {
                throw new InvalidOperationException("Timeouts are not supported on this stream.");
            }
        }

        public abstract int Read(byte[] buffer, int offset, int count);
        public abstract void Write(byte[] buffer, int offset, int count);
        public abstract long Seek(long offset, SeekOrigin origin);
        public abstract void SetLength(long value);
        public abstract void Flush();

        public virtual int ReadByte()
        {
            byte[] buffer = new byte[1];
            int read = Read(buffer, 0, 1);
            return read == 0 ? -1 : buffer[0];
        }

        public virtual void WriteByte(byte value)
        {
            byte[] buffer = new byte[] { value };
            Write(buffer, 0, 1);
        }

        public void CopyTo(Stream destination)
        {
            CopyTo(destination, 81920);
        }

        public virtual void CopyTo(Stream destination, int bufferSize)
        {
            if (destination == null)
            {
                throw new ArgumentNullException("destination");
            }
            if (bufferSize <= 0)
            {
                throw new ArgumentOutOfRangeException("bufferSize");
            }
            if (!CanRead)
            {
                throw new NotSupportedException("The source stream does not support reading.");
            }
            if (!destination.CanWrite)
            {
                throw new NotSupportedException("The destination stream does not support writing.");
            }

            byte[] buffer = new byte[bufferSize];
            int read;
            while ((read = Read(buffer, 0, buffer.Length)) != 0)
            {
                destination.Write(buffer, 0, read);
            }
        }

        public void Dispose()
        {
            Dispose(true);
            GC.SuppressFinalize(this);
        }

        protected virtual void Dispose(bool disposing)
        {
        }

        public virtual void Close()
        {
            Dispose();
        }

        // The checks of .NET's Stream.ValidateBufferArguments: a negative count fails the range check of count.
        protected static void ValidateBufferArguments(byte[] buffer, int offset, int count)
        {
            if (buffer is null)
            {
                throw new ArgumentNullException(nameof(buffer));
            }

            if (offset < 0)
            {
                throw new ArgumentOutOfRangeException(nameof(offset), SR.ArgumentOutOfRange_NeedNonNegNum);
            }

            if ((uint)count > buffer.Length - offset)
            {
                throw new ArgumentOutOfRangeException(nameof(count), SR.Argument_InvalidOffLen);
            }
        }

        protected static void ValidateCopyToArguments(Stream destination, int bufferSize)
        {
            ArgumentNullException.ThrowIfNull(destination);
            ArgumentOutOfRangeException.ThrowIfNegativeOrZero(bufferSize);

            if (!destination.CanWrite)
            {
                if (destination.CanRead)
                {
                    throw new NotSupportedException(SR.NotSupported_UnwritableStream);
                }

                throw new ObjectDisposedException(destination.GetType().Name, SR.ObjectDisposed_StreamClosed);
            }
        }

        // The default buffer of CopyToAsync: 81920 bytes, or what remains of a seekable stream (at least 1).
        private int GetCopyBufferSize()
        {
            const int DefaultCopyBufferSize = 81920;

            int bufferSize = DefaultCopyBufferSize;
            if (CanSeek)
            {
                long length = Length;
                long position = Position;
                if (length <= position)
                {
                    bufferSize = 1;
                }
                else
                {
                    long remaining = length - position;
                    if (remaining > 0)
                    {
                        bufferSize = (int)Math.Min(bufferSize, remaining);
                    }
                }
            }

            return bufferSize;
        }

        public Task CopyToAsync(Stream destination) => CopyToAsync(destination, GetCopyBufferSize());

        public Task CopyToAsync(Stream destination, int bufferSize) => CopyToAsync(destination, bufferSize, CancellationToken.None);

        public virtual Task CopyToAsync(Stream destination, int bufferSize, CancellationToken cancellationToken)
        {
            ValidateCopyToArguments(destination, bufferSize);
            if (!CanRead)
            {
                if (CanWrite)
                {
                    throw new NotSupportedException(SR.NotSupported_UnreadableStream);
                }

                throw new ObjectDisposedException(GetType().Name, SR.ObjectDisposed_StreamClosed);
            }

            return CopyToAsyncCore(this, destination, bufferSize, cancellationToken);
        }

        private static async Task CopyToAsyncCore(Stream source, Stream destination, int bufferSize, CancellationToken cancellationToken)
        {
            byte[] buffer = new byte[bufferSize];
            int bytesRead;
            while ((bytesRead = await source.ReadAsync(buffer, 0, buffer.Length, cancellationToken).ConfigureAwait(false)) != 0)
            {
                await destination.WriteAsync(buffer, 0, bytesRead, cancellationToken).ConfigureAwait(false);
            }
        }

        public Task FlushAsync() => FlushAsync(CancellationToken.None);

        public virtual Task FlushAsync(CancellationToken cancellationToken) =>
            Task.StartOnPool(static state => ((Stream)state).Flush(), this, cancellationToken);

        public Task<int> ReadAsync(byte[] buffer, int offset, int count) => ReadAsync(buffer, offset, count, CancellationToken.None);

        // Read on the thread pool, after every earlier ReadAsync or WriteAsync of this stream has ended, as .NET's
        // semaphore-serialized ReadWriteTask does for streams without asynchronous IO.
        public virtual Task<int> ReadAsync(byte[] buffer, int offset, int count, CancellationToken cancellationToken)
        {
            if (cancellationToken.IsCancellationRequested)
            {
                return Task.FromCanceled<int>(cancellationToken);
            }

            ValidateBufferArguments(buffer, offset, count);
            if (!CanRead)
            {
                throw new NotSupportedException(SR.NotSupported_UnreadableStream);
            }

            return RunSerialized(() => Read(buffer, offset, count));
        }

        public Task WriteAsync(byte[] buffer, int offset, int count) => WriteAsync(buffer, offset, count, CancellationToken.None);

        public virtual Task WriteAsync(byte[] buffer, int offset, int count, CancellationToken cancellationToken)
        {
            if (cancellationToken.IsCancellationRequested)
            {
                return Task.FromCanceled(cancellationToken);
            }

            ValidateBufferArguments(buffer, offset, count);
            if (!CanWrite)
            {
                throw new NotSupportedException(SR.NotSupported_UnwritableStream);
            }

            return RunSerialized(() =>
            {
                Write(buffer, offset, count);
                return 0;
            });
        }

        // The last asynchronous read or write, guarded by _asyncGate (created on first use); the next one starts when it
        // has ended.
        private Task _lastAsyncOperation;
        private object _asyncGate;

        private Task<int> RunSerialized(Func<int> operation)
        {
            object gate = _asyncGate ?? Interlocked.CompareExchange(ref _asyncGate, new object(), null) ?? _asyncGate;
            lock (gate)
            {
                Task previous = _lastAsyncOperation;
                Task<int> next = previous == null || previous.IsCompleted
                    ? Task.StartOnPool<int>(static state => ((Func<int>)state)(), operation)
                    : previous.ContinueWith(_ => operation());
                _lastAsyncOperation = next;
                return next;
            }
        }

        private sealed class NullStream : Stream
        {
            public override bool CanRead => true;
            public override bool CanSeek => true;
            public override bool CanWrite => true;
            public override long Length => 0;
            public override long Position
            {
                get => 0;
                set
                {
                }
            }

            public override int Read(byte[] buffer, int offset, int count)
            {
                return 0;
            }

            public override void Write(byte[] buffer, int offset, int count)
            {
            }
            public override long Seek(long offset, SeekOrigin origin) => 0;
            public override void CopyTo(Stream destination, int bufferSize) { }
            public override void SetLength(long value) { }
            public override void Flush() { }
        }
    }
}

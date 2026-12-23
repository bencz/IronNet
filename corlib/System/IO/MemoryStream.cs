using System.Threading;
using System.Threading.Tasks;

namespace System.IO
{
    /// <summary>
    /// Creates a stream whose backing store is memory
    /// </summary>
    public class MemoryStream : Stream
    {
        private byte[] _buffer;
        private int _position;
        private int _length;
        private int _capacity;
        private bool _writable;
        private bool _expandable;
        private bool _exposable;
        private bool _isOpen;

        public MemoryStream() : this(0)
        {
        }

        public MemoryStream(int capacity)
        {
            if (capacity < 0)
            {
                throw new ArgumentOutOfRangeException("capacity");
            }

            _buffer = new byte[capacity];
            _capacity = capacity;
            _writable = true;
            _expandable = true;
            _exposable = true;
            _isOpen = true;
        }

        public MemoryStream(byte[] buffer) : this(buffer, true)
        {
        }

        public MemoryStream(byte[] buffer, bool writable)
        {
            if (buffer == null)
            {
                throw new ArgumentNullException("buffer");
            }

            _buffer = buffer;
            _length = buffer.Length;
            _capacity = buffer.Length;
            _writable = writable;
            _expandable = false;
            _exposable = false;
            _isOpen = true;
        }

        public override bool CanRead => _isOpen;
        public override bool CanSeek => _isOpen;
        public override bool CanWrite => _writable;

        public override long Length
        {
            get
            {
                EnsureOpen();
                return _length;
            }
        }

        public override long Position
        {
            get
            {
                EnsureOpen();
                return _position;
            }
            set
            {
                if (value < 0 || value > int.MaxValue)
                {
                    throw new ArgumentOutOfRangeException("value");
                }

                EnsureOpen();
                _position = (int)value;
            }
        }

        public virtual int Capacity
        {
            get
            {
                EnsureOpen();
                return _capacity;
            }
            set
            {
                EnsureOpen();

                if (value < _length)
                {
                    throw new ArgumentOutOfRangeException("value");
                }
                if (!_expandable && value != _capacity)
                {
                    throw new NotSupportedException();
                }
                if (value != _capacity)
                {
                    byte[] newBuffer = new byte[value];
                    if (_length > 0)
                    {
                        Array.Copy(_buffer, newBuffer, _length);
                    }

                    _buffer = newBuffer;
                    _capacity = value;
                }
            }
        }

        public override int Read(byte[] buffer, int offset, int count)
        {
            ValidateBufferArguments(buffer, offset, count);
            EnsureOpen();

            int available = _length - _position;
            if (count > available)
            {
                count = available;
            }
            if (count <= 0)
            {
                return 0;
            }

            Array.Copy(_buffer, _position, buffer, offset, count);
            _position += count;
            return count;
        }

        public override void Write(byte[] buffer, int offset, int count)
        {
            ValidateBufferArguments(buffer, offset, count);
            EnsureOpen();
            EnsureWritable();

            long requiredLength = (long)_position + count;
            if (requiredLength > int.MaxValue)
            {
                throw new IOException("Stream was too long.");
            }

            int newPosition = (int)requiredLength;
            if (newPosition > _capacity)
            {
                EnsureCapacity(newPosition);
            }

            if (_position > _length)
            {
                Array.Clear(_buffer, _length, _position - _length);
            }

            Array.Copy(buffer, offset, _buffer, _position, count);
            _position = newPosition;
            if (newPosition > _length)
                _length = newPosition;
        }

        public override long Seek(long offset, SeekOrigin origin)
        {
            EnsureOpen();

            long newPosition;
            switch (origin)
            {
                case SeekOrigin.Begin:
                    newPosition = offset;
                    break;
                case SeekOrigin.Current:
                    newPosition = (long)_position + offset;
                    break;
                case SeekOrigin.End:
                    newPosition = (long)_length + offset;
                    break;
                default:
                    throw new ArgumentException("Invalid seek origin");
            }

            if (newPosition < 0)
            {
                throw new IOException("An attempt was made to move the position before the beginning of the stream.");
            }
            if (newPosition > int.MaxValue)
            {
                throw new ArgumentOutOfRangeException("offset");
            }

            _position = (int)newPosition;
            return _position;
        }

        public override void SetLength(long value)
        {
            if (value < 0 || value > int.MaxValue)
            {
                throw new ArgumentOutOfRangeException("value");
            }

            EnsureOpen();
            EnsureWritable();

            int newLength = (int)value;
            if (newLength > _capacity)
            {
                EnsureCapacity(newLength);
            }
            else if (newLength > _length)
            {
                Array.Clear(_buffer, _length, newLength - _length);
            }

            _length = newLength;
            if (_position > _length)
            {
                _position = _length;
            }
        }

        // The last task ReadAsync returned, given again for the same count, as .NET's CachedCompletedInt32Task.
        private Task<int> _lastReadTask;

        // The async members run at once and report failures through the task, as in .NET.
        public override Task<int> ReadAsync(byte[] buffer, int offset, int count, CancellationToken cancellationToken)
        {
            ValidateBufferArguments(buffer, offset, count);

            if (cancellationToken.IsCancellationRequested)
            {
                return Task.FromCanceled<int>(cancellationToken);
            }

            try
            {
                int n = Read(buffer, offset, count);
                Task<int> last = _lastReadTask;
                if (last != null && last.Result == n)
                {
                    return last;
                }
                return _lastReadTask = Task.FromResult(n);
            }
            catch (OperationCanceledException oce)
            {
                return Task.FromCanceled<int>(oce.CancellationToken);
            }
            catch (Exception exception)
            {
                return Task.FromException<int>(exception);
            }
        }

        public override Task WriteAsync(byte[] buffer, int offset, int count, CancellationToken cancellationToken)
        {
            ValidateBufferArguments(buffer, offset, count);

            if (cancellationToken.IsCancellationRequested)
            {
                return Task.FromCanceled(cancellationToken);
            }

            try
            {
                Write(buffer, offset, count);
                return Task.CompletedTask;
            }
            catch (OperationCanceledException oce)
            {
                return Task.FromCanceled(oce.CancellationToken);
            }
            catch (Exception exception)
            {
                return Task.FromException(exception);
            }
        }

        public override Task FlushAsync(CancellationToken cancellationToken)
        {
            if (cancellationToken.IsCancellationRequested)
            {
                return Task.FromCanceled(cancellationToken);
            }

            try
            {
                Flush();
                return Task.CompletedTask;
            }
            catch (Exception ex)
            {
                return Task.FromException(ex);
            }
        }

        // Copies the rest of this stream in one write; a derived type goes through the base, which calls its ReadAsync.
        public override Task CopyToAsync(Stream destination, int bufferSize, CancellationToken cancellationToken)
        {
            ValidateCopyToArguments(destination, bufferSize);
            EnsureOpen();

            if (GetType() != typeof(MemoryStream))
            {
                return base.CopyToAsync(destination, bufferSize, cancellationToken);
            }

            if (cancellationToken.IsCancellationRequested)
            {
                return Task.FromCanceled(cancellationToken);
            }

            int pos = _position;
            int n = Math.Max(0, _length - _position);
            _position += n;

            if (n == 0)
            {
                return Task.CompletedTask;
            }

            if (destination is not MemoryStream memStrDest)
            {
                return destination.WriteAsync(_buffer, pos, n, cancellationToken);
            }

            try
            {
                memStrDest.Write(_buffer, pos, n);
                return Task.CompletedTask;
            }
            catch (Exception ex)
            {
                return Task.FromException(ex);
            }
        }

        public override void Flush()
        {
        }

        public virtual byte[] ToArray()
        {
            byte[] result = new byte[_length];
            if (_length > 0)
            {
                Array.Copy(_buffer, result, _length);
            }

            return result;
        }

        public virtual byte[] GetBuffer()
        {
            if (!_exposable)
            {
                throw new UnauthorizedAccessException("MemoryStream's internal buffer cannot be accessed.");
            }

            return _buffer;
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing)
            {
                _isOpen = false;
                _writable = false;
                _expandable = false;
            }
        }

        private void EnsureOpen()
        {
            if (!_isOpen)
            {
                throw new ObjectDisposedException(null, SR.ObjectDisposed_StreamClosed);
            }
        }

        private void EnsureWritable()
        {
            if (!_writable)
            {
                throw new NotSupportedException("Stream does not support writing.");
            }
        }

        private void EnsureCapacity(int value)
        {
            if (value <= _capacity)
            {
                return;
            }
            if (!_expandable)
            {
                throw new NotSupportedException("Memory stream is not expandable.");
            }

            int newCapacity = value;
            if (newCapacity < 256)
            {
                newCapacity = 256;
            }

            if (_capacity <= int.MaxValue / 2)
            {
                int doubledCapacity = _capacity * 2;
                if (newCapacity < doubledCapacity)
                {
                    newCapacity = doubledCapacity;
                }
            }

            Capacity = newCapacity;
        }
    }
}

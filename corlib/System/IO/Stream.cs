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

        protected static void ValidateBufferArguments(byte[] buffer, int offset, int count)
        {
            if (buffer == null)
            {
                throw new ArgumentNullException("buffer");
            }
            if (offset < 0)
            {
                throw new ArgumentOutOfRangeException("offset");
            }
            if (count < 0)
            {
                throw new ArgumentOutOfRangeException("count");
            }
            if (offset > buffer.Length || count > buffer.Length - offset)
            {
                throw new ArgumentException("Offset and length were out of bounds for the array.");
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

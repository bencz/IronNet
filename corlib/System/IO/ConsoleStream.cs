namespace System.IO
{
    // The stream Console.OpenStandardInput/Output/Error returns: unbuffered bytes to or from a standard stream.
    internal sealed class ConsoleStream : Stream
    {
        private readonly int _stream;

        internal ConsoleStream(int stream)
        {
            _stream = stream;
        }

        public override bool CanRead => _stream == ConsolePal.StdIn;

        public override bool CanWrite => _stream != ConsolePal.StdIn;

        public override bool CanSeek => false;

        public override long Length => throw new NotSupportedException(SR.NotSupported_UnseekableStream);

        public override long Position
        {
            get => throw new NotSupportedException(SR.NotSupported_UnseekableStream);
            set => throw new NotSupportedException(SR.NotSupported_UnseekableStream);
        }

        public override void Flush()
        {
        }

        public override int Read(byte[] buffer, int offset, int count)
        {
            ValidateRange(buffer, offset, count);
            if (!CanRead)
            {
                throw new NotSupportedException(SR.NotSupported_UnreadableStream);
            }
            if (count == 0)
            {
                return 0;
            }

            if (offset == 0)
            {
                return ConsolePal.ReadBytes(buffer, count);
            }

            byte[] temporary = new byte[count];
            int read = ConsolePal.ReadBytes(temporary, count);
            Array.Copy(temporary, 0, buffer, offset, read);
            return read;
        }

        public override void Write(byte[] buffer, int offset, int count)
        {
            ValidateRange(buffer, offset, count);
            if (!CanWrite)
            {
                throw new NotSupportedException(SR.NotSupported_UnwritableStream);
            }
            ConsolePal.WriteBytes(_stream, buffer, offset, count);
        }

        public override long Seek(long offset, SeekOrigin origin)
        {
            throw new NotSupportedException(SR.NotSupported_UnseekableStream);
        }

        public override void SetLength(long value)
        {
            throw new NotSupportedException(SR.NotSupported_UnseekableStream);
        }

        private static void ValidateRange(byte[] buffer, int offset, int count)
        {
            ArgumentNullException.ThrowIfNull(buffer);
            ArgumentOutOfRangeException.ThrowIfNegative(offset);
            ArgumentOutOfRangeException.ThrowIfNegative(count);
            if (buffer.Length - offset < count)
            {
                throw new ArgumentException(SR.Argument_InvalidOffLen);
            }
        }
    }
}

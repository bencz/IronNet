namespace System.Text
{
    // The encoder of an encoding: for the built-in encodings it keeps a trailing high surrogate between calls
    // (EncodeCore with flush false); for others it forwards to the encoding, without state.
    internal sealed class DefaultEncoder : Encoder
    {
        private readonly Encoding _encoding;
        private char[] _pending = Array.Empty<char>();

        internal DefaultEncoder(Encoding encoding)
        {
            _encoding = encoding;
        }

        public override void Reset()
        {
            _pending = Array.Empty<char>();
        }

        public override int GetByteCount(char[] chars, int index, int count, bool flush)
        {
            Encoding.ValidateCharRange(chars, index, count);
            if (!_encoding.HasCores)
            {
                return _encoding.GetByteCount(chars, index, count);
            }

            char[] input = Combine(chars, index, count);
            return _encoding.EncodeCore(input, 0, input.Length, null, 0, flush, out _);
        }

        public override int GetBytes(char[] chars, int charIndex, int charCount, byte[] bytes, int byteIndex, bool flush)
        {
            Encoding.ValidateGetBytes(chars, charIndex, charCount, bytes, byteIndex);
            if (!_encoding.HasCores)
            {
                return _encoding.GetBytes(chars, charIndex, charCount, bytes, byteIndex);
            }

            char[] input = Combine(chars, charIndex, charCount);
            int written = _encoding.EncodeCore(input, 0, input.Length, bytes, byteIndex, flush, out int charsUsed);
            int remaining = input.Length - charsUsed;
            char[] pending = remaining == 0 ? Array.Empty<char>() : new char[remaining];
            Array.Copy(input, charsUsed, pending, 0, remaining);
            _pending = pending;
            return written;
        }

        private char[] Combine(char[] chars, int index, int count)
        {
            char[] input = new char[_pending.Length + count];
            Array.Copy(_pending, input, _pending.Length);
            Array.Copy(chars, index, input, _pending.Length, count);
            return input;
        }
    }
}

namespace System.Text
{
    // The decoder of an encoding: for the built-in encodings it keeps an incomplete trailing byte sequence between
    // calls (DecodeCore with flush false); for others it forwards to the encoding, without state.
    internal sealed class DefaultDecoder : Decoder
    {
        private readonly Encoding _encoding;
        private byte[] _pending = Array.Empty<byte>();

        internal DefaultDecoder(Encoding encoding)
        {
            _encoding = encoding;
        }

        public override void Reset()
        {
            _pending = Array.Empty<byte>();
        }

        public override int GetCharCount(byte[] bytes, int index, int count)
        {
            return GetCharCount(bytes, index, count, false);
        }

        public override int GetCharCount(byte[] bytes, int index, int count, bool flush)
        {
            Encoding.ValidateByteRange(bytes, index, count);
            if (!_encoding.HasCores)
            {
                return _encoding.GetCharCount(bytes, index, count);
            }

            return Decode(Combine(bytes, index, count), null, 0, flush, out _);
        }

        public override int GetChars(byte[] bytes, int byteIndex, int byteCount, char[] chars, int charIndex)
        {
            return GetChars(bytes, byteIndex, byteCount, chars, charIndex, false);
        }

        public override int GetChars(byte[] bytes, int byteIndex, int byteCount, char[] chars, int charIndex, bool flush)
        {
            Encoding.ValidateGetChars(bytes, byteIndex, byteCount, chars, charIndex);
            if (!_encoding.HasCores)
            {
                return _encoding.GetChars(bytes, byteIndex, byteCount, chars, charIndex);
            }

            byte[] input = Combine(bytes, byteIndex, byteCount);
            int written = Decode(input, chars, charIndex, flush, out int bytesUsed);
            int remaining = input.Length - bytesUsed;
            byte[] pending = remaining == 0 ? Array.Empty<byte>() : new byte[remaining];
            Array.Copy(input, bytesUsed, pending, 0, remaining);
            _pending = pending;
            return written;
        }

        private int Decode(byte[] input, char[] chars, int charIndex, bool flush, out int bytesUsed)
        {
            try
            {
                return _encoding.DecodeCore(input, 0, input.Length, chars, charIndex, flush, out bytesUsed);
            }
            catch (DecoderFallbackException e) when (_pending.Length != 0)
            {
                // .NET counts the index from the bytes of this call, so bytes held from earlier calls come before 0.
                throw Encoding.InvalidBytes(e.BytesUnknown, 0, e.BytesUnknown.Length, e.Index - _pending.Length);
            }
        }

        private byte[] Combine(byte[] bytes, int index, int count)
        {
            byte[] input = new byte[_pending.Length + count];
            Array.Copy(_pending, input, _pending.Length);
            Array.Copy(bytes, index, input, _pending.Length, count);
            return input;
        }
    }
}

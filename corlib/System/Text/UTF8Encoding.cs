// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Text/UTF8Encoding.cs
// (adapted for IronNet: transcoding by DecodeCore/EncodeCore; invalid input becomes U+FFFD per maximal invalid
// subsequence, as .NET does, or throws with throwOnInvalidBytes).

namespace System.Text
{
    public class UTF8Encoding : Encoding
    {
        private static readonly byte[] s_preamble = new byte[] { 0xEF, 0xBB, 0xBF };

        private readonly bool _emitUTF8Identifier;
        private readonly bool _isThrowException;

        public UTF8Encoding()
            : this(false)
        {
        }

        public UTF8Encoding(bool encoderShouldEmitUTF8Identifier)
            : this(encoderShouldEmitUTF8Identifier, false)
        {
        }

        public UTF8Encoding(bool encoderShouldEmitUTF8Identifier, bool throwOnInvalidBytes)
            : base(CodePageUTF8)
        {
            _emitUTF8Identifier = encoderShouldEmitUTF8Identifier;
            _isThrowException = throwOnInvalidBytes;
        }

        public override string WebName => "utf-8";

        public override string EncodingName => "Unicode (UTF-8)";

        public override byte[] GetPreamble()
        {
            return _emitUTF8Identifier ? (byte[])s_preamble.Clone() : Array.Empty<byte>();
        }

        public override int GetMaxByteCount(int charCount)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(charCount);
            return ValidateMaxCount(((long)charCount + 1) * 3, nameof(charCount), true);
        }

        public override int GetMaxCharCount(int byteCount)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(byteCount);
            return ValidateMaxCount((long)byteCount + 1, nameof(byteCount), false);
        }

        public override bool Equals(object value)
        {
            return value is UTF8Encoding that && _emitUTF8Identifier == that._emitUTF8Identifier && _isThrowException == that._isThrowException;
        }

        public override int GetHashCode()
        {
            return CodePageUTF8 + (_emitUTF8Identifier ? 1 : 0);
        }

        public override Decoder GetDecoder()
        {
            return new DefaultDecoder(this);
        }

        public override Encoder GetEncoder()
        {
            return new DefaultEncoder(this);
        }

        public override int GetByteCount(char[] chars, int index, int count)
        {
            ValidateCharRange(chars, index, count);
            return EncodeCore(chars, index, count, null, 0, true, out _);
        }

        public override int GetByteCount(string s)
        {
            ArgumentNullException.ThrowIfNull(s);
            char[] chars = s.ToCharArray();
            return EncodeCore(chars, 0, chars.Length, null, 0, true, out _);
        }

        public override int GetBytes(char[] chars, int charIndex, int charCount, byte[] bytes, int byteIndex)
        {
            ValidateGetBytes(chars, charIndex, charCount, bytes, byteIndex);
            return EncodeCore(chars, charIndex, charCount, bytes, byteIndex, true, out _);
        }

        public override int GetBytes(string s, int charIndex, int charCount, byte[] bytes, int byteIndex)
        {
            if (s is null || bytes is null)
            {
                throw new ArgumentNullException(s is null ? nameof(s) : nameof(bytes), SR.ArgumentNull_Array);
            }
            if ((charIndex | charCount) < 0)
            {
                throw new ArgumentOutOfRangeException(charIndex < 0 ? nameof(charIndex) : nameof(charCount), SR.ArgumentOutOfRange_NeedNonNegNum);
            }
            if (s.Length - charIndex < charCount)
            {
                throw new ArgumentOutOfRangeException(nameof(s), SR.ArgumentOutOfRange_IndexCount);
            }
            if ((uint)byteIndex > bytes.Length)
            {
                throw new ArgumentOutOfRangeException(nameof(byteIndex), SR.ArgumentOutOfRange_IndexMustBeLessOrEqual);
            }
            return EncodeCore(s.ToCharArray(charIndex, charCount), 0, charCount, bytes, byteIndex, true, out _);
        }

        public override byte[] GetBytes(string s)
        {
            ArgumentNullException.ThrowIfNull(s);
            char[] chars = s.ToCharArray();
            byte[] bytes = new byte[EncodeCore(chars, 0, chars.Length, null, 0, true, out _)];
            EncodeCore(chars, 0, chars.Length, bytes, 0, true, out _);
            return bytes;
        }

        public override int GetCharCount(byte[] bytes, int index, int count)
        {
            ValidateByteRange(bytes, index, count);
            return DecodeCore(bytes, index, count, null, 0, true, out _);
        }

        public override int GetChars(byte[] bytes, int byteIndex, int byteCount, char[] chars, int charIndex)
        {
            ValidateGetChars(bytes, byteIndex, byteCount, chars, charIndex);
            return DecodeCore(bytes, byteIndex, byteCount, chars, charIndex, true, out _);
        }

        public override string GetString(byte[] bytes, int index, int count)
        {
            ValidateByteRange(bytes, index, count);
            char[] chars = new char[DecodeCore(bytes, index, count, null, 0, true, out _)];
            DecodeCore(bytes, index, count, chars, 0, true, out _);
            return new string(chars);
        }

        internal override string EncoderFallbackTypeName => _isThrowException ? "System.Text.EncoderExceptionFallback" : base.EncoderFallbackTypeName;

        internal override string DecoderFallbackTypeName => _isThrowException ? "System.Text.DecoderExceptionFallback" : base.DecoderFallbackTypeName;

        internal override bool HasCores => true;
        // Lead bytes C2..F4 start a sequence; the second byte's valid range depends on the lead (no overlongs, no
        // surrogates, nothing above U+10FFFF). An invalid or truncated sequence is replaced by one U+FFFD for its
        // maximal valid prefix, and decoding resumes at the byte that broke it.
        internal override int DecodeCore(byte[] bytes, int index, int count, char[] chars, int charIndex, bool flush, out int bytesUsed)
        {
            int position = charIndex;
            int i = index;
            int end = index + count;
            while (i < end)
            {
                int b = bytes[i];
                if (b < 0x80)
                {
                    PutChar(chars, ref position, (char)b);
                    i++;
                    continue;
                }

                int needed;
                int codePoint;
                int lower = 0x80;
                int upper = 0xBF;
                if (b >= 0xC2 && b <= 0xDF)
                {
                    needed = 1;
                    codePoint = b & 0x1F;
                }
                else if (b >= 0xE0 && b <= 0xEF)
                {
                    needed = 2;
                    codePoint = b & 0x0F;
                    if (b == 0xE0)
                    {
                        lower = 0xA0;
                    }
                    else if (b == 0xED)
                    {
                        upper = 0x9F;
                    }
                }
                else if (b >= 0xF0 && b <= 0xF4)
                {
                    needed = 3;
                    codePoint = b & 0x07;
                    if (b == 0xF0)
                    {
                        lower = 0x90;
                    }
                    else if (b == 0xF4)
                    {
                        upper = 0x8F;
                    }
                }
                else
                {
                    Invalid(bytes, i, 1, i - index, chars, ref position);
                    i++;
                    continue;
                }

                int consumed = 1;
                bool valid = true;
                while (consumed <= needed)
                {
                    if (i + consumed >= end)
                    {
                        if (!flush)
                        {
                            bytesUsed = i - index;
                            return position - charIndex;
                        }
                        valid = false;
                        break;
                    }

                    int next = bytes[i + consumed];
                    if (next < lower || next > upper)
                    {
                        valid = false;
                        break;
                    }

                    codePoint = (codePoint << 6) | (next & 0x3F);
                    lower = 0x80;
                    upper = 0xBF;
                    consumed++;
                }

                if (!valid)
                {
                    Invalid(bytes, i, consumed, i - index, chars, ref position);
                    i += consumed;
                    continue;
                }

                if (codePoint >= 0x10000)
                {
                    codePoint -= 0x10000;
                    PutChar(chars, ref position, (char)(0xD800 + (codePoint >> 10)));
                    PutChar(chars, ref position, (char)(0xDC00 + (codePoint & 0x3FF)));
                }
                else
                {
                    PutChar(chars, ref position, (char)codePoint);
                }
                i += consumed;
            }

            bytesUsed = count;
            return position - charIndex;
        }

        // reportedIndex is the exception's Index: relative to the start of the call's input, as in .NET.
        private void Invalid(byte[] bytes, int index, int count, int reportedIndex, char[] chars, ref int position)
        {
            if (_isThrowException)
            {
                throw InvalidBytes(bytes, index, count, reportedIndex);
            }
            PutChar(chars, ref position, '\uFFFD');
        }

        // A lone surrogate is encoded as U+FFFD (EF BF BD), or throws with throwOnInvalidBytes.
        internal override int EncodeCore(char[] chars, int index, int count, byte[] bytes, int byteIndex, bool flush, out int charsUsed)
        {
            int position = byteIndex;
            int i = index;
            int end = index + count;
            while (i < end)
            {
                int c = chars[i];
                if (c < 0x80)
                {
                    PutByte(bytes, ref position, c);
                    i++;
                    continue;
                }
                if (c < 0x800)
                {
                    PutByte(bytes, ref position, 0xC0 | (c >> 6));
                    PutByte(bytes, ref position, 0x80 | (c & 0x3F));
                    i++;
                    continue;
                }
                if (char.IsHighSurrogate((char)c))
                {
                    if (i + 1 >= end && !flush)
                    {
                        charsUsed = i - index;
                        return position - byteIndex;
                    }
                    if (i + 1 < end && char.IsLowSurrogate(chars[i + 1]))
                    {
                        int codePoint = char.ConvertToUtf32((char)c, chars[i + 1]);
                        PutByte(bytes, ref position, 0xF0 | (codePoint >> 18));
                        PutByte(bytes, ref position, 0x80 | ((codePoint >> 12) & 0x3F));
                        PutByte(bytes, ref position, 0x80 | ((codePoint >> 6) & 0x3F));
                        PutByte(bytes, ref position, 0x80 | (codePoint & 0x3F));
                        i += 2;
                        continue;
                    }
                }
                if (char.IsSurrogate((char)c))
                {
                    if (_isThrowException)
                    {
                        throw InvalidChar((char)c, i - index);
                    }
                    c = 0xFFFD;
                }
                PutByte(bytes, ref position, 0xE0 | (c >> 12));
                PutByte(bytes, ref position, 0x80 | ((c >> 6) & 0x3F));
                PutByte(bytes, ref position, 0x80 | (c & 0x3F));
                i++;
            }

            charsUsed = count;
            return position - byteIndex;
        }
    }
}

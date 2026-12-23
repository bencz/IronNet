// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Text/UTF32Encoding.cs
// (adapted for IronNet: transcoding by DecodeCore/EncodeCore; invalid input becomes U+FFFD, or throws with
// throwOnInvalidCharacters).

namespace System.Text
{
    public sealed class UTF32Encoding : Encoding
    {
        private readonly bool _bigEndian;
        private readonly bool _emitUTF32ByteOrderMark;
        private readonly bool _isThrowException;

        public UTF32Encoding()
            : this(false, true)
        {
        }

        public UTF32Encoding(bool bigEndian, bool byteOrderMark)
            : this(bigEndian, byteOrderMark, false)
        {
        }

        public UTF32Encoding(bool bigEndian, bool byteOrderMark, bool throwOnInvalidCharacters)
            : base(bigEndian ? CodePageUTF32BE : CodePageUTF32)
        {
            _bigEndian = bigEndian;
            _emitUTF32ByteOrderMark = byteOrderMark;
            _isThrowException = throwOnInvalidCharacters;
        }

        public override string WebName => _bigEndian ? "utf-32BE" : "utf-32";

        public override string EncodingName => _bigEndian ? "Unicode (UTF-32 Big-Endian)" : "Unicode (UTF-32)";

        public override byte[] GetPreamble()
        {
            if (!_emitUTF32ByteOrderMark)
            {
                return Array.Empty<byte>();
            }
            return _bigEndian ? new byte[] { 0x00, 0x00, 0xFE, 0xFF } : new byte[] { 0xFF, 0xFE, 0x00, 0x00 };
        }

        public override int GetMaxByteCount(int charCount)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(charCount);
            return ValidateMaxCount(((long)charCount + 1) * 4, nameof(charCount), true);
        }

        public override int GetMaxCharCount(int byteCount)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(byteCount);
            return ValidateMaxCount((long)byteCount / 2 + 2, nameof(byteCount), false);
        }

        public override bool Equals(object value)
        {
            return value is UTF32Encoding that && _emitUTF32ByteOrderMark == that._emitUTF32ByteOrderMark &&
                   _bigEndian == that._bigEndian && _isThrowException == that._isThrowException;
        }

        public override int GetHashCode()
        {
            return CodePage + (_emitUTF32ByteOrderMark ? 4 : 0) + (_bigEndian ? 8 : 0);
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
        // Four bytes per code point; a surrogate or a value above U+10FFFF, or a truncated tail, decodes to U+FFFD.
        internal override int DecodeCore(byte[] bytes, int index, int count, char[] chars, int charIndex, bool flush, out int bytesUsed)
        {
            int position = charIndex;
            int i = index;
            int end = index + count;
            while (i < end)
            {
                if (end - i < 4)
                {
                    if (!flush)
                    {
                        bytesUsed = i - index;
                        return position - charIndex;
                    }
                    Invalid(bytes, i, end - i, i - index, chars, ref position);
                    break;
                }

                uint codePoint = _bigEndian
                    ? ((uint)bytes[i] << 24) | ((uint)bytes[i + 1] << 16) | ((uint)bytes[i + 2] << 8) | bytes[i + 3]
                    : ((uint)bytes[i + 3] << 24) | ((uint)bytes[i + 2] << 16) | ((uint)bytes[i + 1] << 8) | bytes[i];
                if (codePoint > 0x10FFFF || (codePoint >= 0xD800 && codePoint <= 0xDFFF))
                {
                    Invalid(bytes, i, 4, i - index, chars, ref position);
                }
                else if (codePoint >= 0x10000)
                {
                    codePoint -= 0x10000;
                    PutChar(chars, ref position, (char)(0xD800 + (codePoint >> 10)));
                    PutChar(chars, ref position, (char)(0xDC00 + (codePoint & 0x3FF)));
                }
                else
                {
                    PutChar(chars, ref position, (char)codePoint);
                }
                i += 4;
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

        internal override int EncodeCore(char[] chars, int index, int count, byte[] bytes, int byteIndex, bool flush, out int charsUsed)
        {
            int position = byteIndex;
            int i = index;
            int end = index + count;
            while (i < end)
            {
                int codePoint = chars[i];
                if (char.IsHighSurrogate(chars[i]))
                {
                    if (i + 1 >= end && !flush)
                    {
                        charsUsed = i - index;
                        return position - byteIndex;
                    }
                    if (i + 1 < end && char.IsLowSurrogate(chars[i + 1]))
                    {
                        codePoint = char.ConvertToUtf32(chars[i], chars[i + 1]);
                        i++;
                    }
                }
                if (codePoint >= 0xD800 && codePoint <= 0xDFFF)
                {
                    if (_isThrowException)
                    {
                        throw InvalidChar((char)codePoint, i - index);
                    }
                    codePoint = 0xFFFD;
                }
                if (_bigEndian)
                {
                    PutByte(bytes, ref position, codePoint >> 24);
                    PutByte(bytes, ref position, (codePoint >> 16) & 0xFF);
                    PutByte(bytes, ref position, (codePoint >> 8) & 0xFF);
                    PutByte(bytes, ref position, codePoint & 0xFF);
                }
                else
                {
                    PutByte(bytes, ref position, codePoint & 0xFF);
                    PutByte(bytes, ref position, (codePoint >> 8) & 0xFF);
                    PutByte(bytes, ref position, (codePoint >> 16) & 0xFF);
                    PutByte(bytes, ref position, codePoint >> 24);
                }
                i++;
            }

            charsUsed = count;
            return position - byteIndex;
        }
    }
}

// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Text/UnicodeEncoding.cs
// (adapted for IronNet: transcoding by DecodeCore/EncodeCore; invalid input becomes U+FFFD, or throws with
// throwOnInvalidBytes).

namespace System.Text
{
    public class UnicodeEncoding : Encoding
    {
        public const int CharSize = 2;

        private readonly bool _bigEndian;
        private readonly bool _byteOrderMark;
        private readonly bool _isThrowException;

        public UnicodeEncoding()
            : this(false, true)
        {
        }

        public UnicodeEncoding(bool bigEndian, bool byteOrderMark)
            : this(bigEndian, byteOrderMark, false)
        {
        }

        public UnicodeEncoding(bool bigEndian, bool byteOrderMark, bool throwOnInvalidBytes)
            : base(bigEndian ? CodePageBigEndian : CodePageUnicode)
        {
            _bigEndian = bigEndian;
            _byteOrderMark = byteOrderMark;
            _isThrowException = throwOnInvalidBytes;
        }

        public override string WebName => _bigEndian ? "utf-16BE" : "utf-16";

        public override string EncodingName => _bigEndian ? "Unicode (Big-Endian)" : "Unicode";

        public override byte[] GetPreamble()
        {
            if (!_byteOrderMark)
            {
                return Array.Empty<byte>();
            }
            return _bigEndian ? new byte[] { 0xFE, 0xFF } : new byte[] { 0xFF, 0xFE };
        }

        public override int GetMaxByteCount(int charCount)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(charCount);
            return ValidateMaxCount(((long)charCount + 1) * 2, nameof(charCount), true);
        }

        public override int GetMaxCharCount(int byteCount)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(byteCount);
            return ValidateMaxCount((long)(byteCount >> 1) + (byteCount & 1) + 1, nameof(byteCount), false);
        }

        public override bool Equals(object value)
        {
            return value is UnicodeEncoding that && CodePage == that.CodePage && _byteOrderMark == that._byteOrderMark &&
                   _bigEndian == that._bigEndian && _isThrowException == that._isThrowException;
        }

        public override int GetHashCode()
        {
            return CodePage + (_byteOrderMark ? 4 : 0) + (_bigEndian ? 8 : 0);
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
        // Code units in the encoding's byte order; a lone surrogate or an odd trailing byte decodes to U+FFFD.
        internal override int DecodeCore(byte[] bytes, int index, int count, char[] chars, int charIndex, bool flush, out int bytesUsed)
        {
            int position = charIndex;
            int i = index;
            int end = index + count;
            while (i < end)
            {
                if (end - i < 2)
                {
                    if (!flush)
                    {
                        bytesUsed = i - index;
                        return position - charIndex;
                    }
                    Invalid(bytes, i, 1, i - index, chars, ref position);
                    i++;
                    continue;
                }

                char c = ReadUnit(bytes, i);
                if (char.IsHighSurrogate(c))
                {
                    if (end - i < 4)
                    {
                        if (!flush)
                        {
                            bytesUsed = i - index;
                            return position - charIndex;
                        }
                        Invalid(bytes, i, 2, i - index, chars, ref position);
                        i += 2;
                        continue;
                    }

                    char low = ReadUnit(bytes, i + 2);
                    if (char.IsLowSurrogate(low))
                    {
                        PutChar(chars, ref position, c);
                        PutChar(chars, ref position, low);
                        i += 4;
                        continue;
                    }

                    Invalid(bytes, i, 2, i + 2 - index, chars, ref position);
                    i += 2;
                    continue;
                }

                if (char.IsLowSurrogate(c))
                {
                    Invalid(bytes, i, 2, i - index, chars, ref position);
                }
                else
                {
                    PutChar(chars, ref position, c);
                }
                i += 2;
            }

            bytesUsed = count;
            return position - charIndex;
        }

        private char ReadUnit(byte[] bytes, int index)
        {
            return _bigEndian ? (char)((bytes[index] << 8) | bytes[index + 1]) : (char)(bytes[index] | (bytes[index + 1] << 8));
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
                char c = chars[i];
                if (char.IsHighSurrogate(c))
                {
                    if (i + 1 >= end && !flush)
                    {
                        charsUsed = i - index;
                        return position - byteIndex;
                    }
                    if (i + 1 < end && char.IsLowSurrogate(chars[i + 1]))
                    {
                        WriteUnit(bytes, ref position, c);
                        WriteUnit(bytes, ref position, chars[i + 1]);
                        i += 2;
                        continue;
                    }
                }
                if (char.IsSurrogate(c))
                {
                    if (_isThrowException)
                    {
                        throw InvalidChar(c, i - index);
                    }
                    c = '\uFFFD';
                }
                WriteUnit(bytes, ref position, c);
                i++;
            }

            charsUsed = count;
            return position - byteIndex;
        }

        private void WriteUnit(byte[] bytes, ref int position, char c)
        {
            if (_bigEndian)
            {
                PutByte(bytes, ref position, c >> 8);
                PutByte(bytes, ref position, c & 0xFF);
            }
            else
            {
                PutByte(bytes, ref position, c & 0xFF);
                PutByte(bytes, ref position, c >> 8);
            }
        }
    }
}

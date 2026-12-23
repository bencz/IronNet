// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Text/Latin1Encoding.cs
// (adapted for IronNet: transcoding by DecodeCore/EncodeCore with the replacement fallback "?").

namespace System.Text
{
    internal sealed class Latin1Encoding : Encoding
    {
        internal Latin1Encoding()
            : base(CodePageLatin1)
        {
        }

        public override string WebName => "iso-8859-1";

        public override string EncodingName => "Western European (ISO)";

        public override int WindowsCodePage => 1252;

        public override bool IsSingleByte => true;

        public override int GetMaxByteCount(int charCount)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(charCount);
            return ValidateMaxCount((long)charCount + 1, nameof(charCount), true);
        }

        public override int GetMaxCharCount(int byteCount)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(byteCount);
            return ValidateMaxCount(byteCount, nameof(byteCount), false);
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

        internal override bool HasCores => true;
        internal override int DecodeCore(byte[] bytes, int index, int count, char[] chars, int charIndex, bool flush, out int bytesUsed)
        {
            int position = charIndex;
            for (int i = index; i < index + count; i++)
            {
                int b = bytes[i];
                PutChar(chars, ref position, b <= 0xFF ? (char)b : '?');
            }
            bytesUsed = count;
            return position - charIndex;
        }

        // Chars outside Latin-1 take .NET's best-fit fallback: a mapped char, else '?'; a surrogate pair becomes "??".
        // Without flush a trailing high surrogate stays pending until the next call.
        internal override int EncodeCore(char[] chars, int index, int count, byte[] bytes, int byteIndex, bool flush, out int charsUsed)
        {
            int position = byteIndex;
            int end = index + count;
            int i = index;
            for (; i < end; i++)
            {
                char c = chars[i];
                if (c <= 0xFF)
                {
                    PutByte(bytes, ref position, c);
                }
                else if (char.IsHighSurrogate(c) && i + 1 < end && char.IsLowSurrogate(chars[i + 1]))
                {
                    PutByte(bytes, ref position, '?');
                    PutByte(bytes, ref position, '?');
                    i++;
                }
                else if (char.IsHighSurrogate(c) && i + 1 == end && !flush)
                {
                    break;
                }
                else
                {
                    char bestFit = Latin1BestFit.TryBestFit(c);
                    PutByte(bytes, ref position, bestFit != '\0' ? bestFit : '?');
                }
            }

            charsUsed = i - index;
            return position - byteIndex;
        }

        internal override string EncoderFallbackTypeName => Latin1BestFit.FallbackTypeName;
    }
}

// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Text/Decoder.cs
// (adapted for IronNet: no fallback buffer).

namespace System.Text
{
    public abstract class Decoder
    {
        protected Decoder()
        {
        }

        public virtual void Reset()
        {
            byte[] byteArray = Array.Empty<byte>();
            char[] charArray = new char[GetCharCount(byteArray, 0, 0, true)];
            GetChars(byteArray, 0, 0, charArray, 0, true);
        }

        public abstract int GetCharCount(byte[] bytes, int index, int count);

        public virtual int GetCharCount(byte[] bytes, int index, int count, bool flush)
        {
            return GetCharCount(bytes, index, count);
        }

        public virtual unsafe int GetCharCount(byte* bytes, int count, bool flush)
        {
            ArgumentNullException.ThrowIfNull(bytes);
            ArgumentOutOfRangeException.ThrowIfNegative(count);

            byte[] arrbyte = new byte[count];
            for (int index = 0; index < count; index++)
            {
                arrbyte[index] = bytes[index];
            }

            return GetCharCount(arrbyte, 0, count, flush);
        }

        public abstract int GetChars(byte[] bytes, int byteIndex, int byteCount, char[] chars, int charIndex);

        public virtual int GetChars(byte[] bytes, int byteIndex, int byteCount, char[] chars, int charIndex, bool flush)
        {
            return GetChars(bytes, byteIndex, byteCount, chars, charIndex);
        }

        public virtual unsafe int GetChars(byte* bytes, int byteCount, char* chars, int charCount, bool flush)
        {
            ArgumentNullException.ThrowIfNull(chars);
            ArgumentNullException.ThrowIfNull(bytes);
            ArgumentOutOfRangeException.ThrowIfNegative(byteCount);
            ArgumentOutOfRangeException.ThrowIfNegative(charCount);

            byte[] arrByte = new byte[byteCount];
            for (int index = 0; index < byteCount; index++)
            {
                arrByte[index] = bytes[index];
            }

            char[] arrChar = new char[charCount];
            int result = GetChars(arrByte, 0, byteCount, arrChar, 0, flush);
            if (result < charCount)
            {
                charCount = result;
            }

            for (int index = 0; index < charCount; index++)
            {
                chars[index] = arrChar[index];
            }

            return charCount;
        }

        public virtual void Convert(byte[] bytes, int byteIndex, int byteCount, char[] chars, int charIndex, int charCount, bool flush,
                                    out int bytesUsed, out int charsUsed, out bool completed)
        {
            ArgumentNullException.ThrowIfNull(bytes);
            ArgumentNullException.ThrowIfNull(chars);
            ArgumentOutOfRangeException.ThrowIfNegative(byteIndex);
            ArgumentOutOfRangeException.ThrowIfNegative(byteCount);
            ArgumentOutOfRangeException.ThrowIfNegative(charIndex);
            ArgumentOutOfRangeException.ThrowIfNegative(charCount);

            if (bytes.Length - byteIndex < byteCount)
            {
                throw new ArgumentOutOfRangeException(nameof(bytes), SR.ArgumentOutOfRange_IndexCountBuffer);
            }

            if (chars.Length - charIndex < charCount)
            {
                throw new ArgumentOutOfRangeException(nameof(chars), SR.ArgumentOutOfRange_IndexCountBuffer);
            }

            bytesUsed = byteCount;

            while (bytesUsed > 0)
            {
                if (GetCharCount(bytes, byteIndex, bytesUsed, flush) <= charCount)
                {
                    charsUsed = GetChars(bytes, byteIndex, bytesUsed, chars, charIndex, flush);
                    completed = bytesUsed == byteCount;
                    return;
                }

                flush = false;
                bytesUsed /= 2;
            }

            throw new ArgumentException(SR.Argument_ConversionOverflow);
        }

        public virtual unsafe void Convert(byte* bytes, int byteCount, char* chars, int charCount, bool flush,
                                           out int bytesUsed, out int charsUsed, out bool completed)
        {
            ArgumentNullException.ThrowIfNull(chars);
            ArgumentNullException.ThrowIfNull(bytes);
            ArgumentOutOfRangeException.ThrowIfNegative(byteCount);
            ArgumentOutOfRangeException.ThrowIfNegative(charCount);

            bytesUsed = byteCount;

            while (bytesUsed > 0)
            {
                if (GetCharCount(bytes, bytesUsed, flush) <= charCount)
                {
                    charsUsed = GetChars(bytes, bytesUsed, chars, charCount, flush);
                    completed = bytesUsed == byteCount;
                    return;
                }

                flush = false;
                bytesUsed /= 2;
            }

            throw new ArgumentException(SR.Argument_ConversionOverflow);
        }
    }
}

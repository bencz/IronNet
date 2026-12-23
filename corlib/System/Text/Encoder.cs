// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Text/Encoder.cs
// (adapted for IronNet: no fallback buffer).

namespace System.Text
{
    public abstract class Encoder
    {
        protected Encoder()
        {
        }

        public virtual void Reset()
        {
            char[] charArray = Array.Empty<char>();
            byte[] byteArray = new byte[GetByteCount(charArray, 0, 0, true)];
            GetBytes(charArray, 0, 0, byteArray, 0, true);
        }

        public abstract int GetByteCount(char[] chars, int index, int count, bool flush);

        public virtual unsafe int GetByteCount(char* chars, int count, bool flush)
        {
            ArgumentNullException.ThrowIfNull(chars);
            ArgumentOutOfRangeException.ThrowIfNegative(count);

            char[] arrChar = new char[count];
            for (int index = 0; index < count; index++)
            {
                arrChar[index] = chars[index];
            }

            return GetByteCount(arrChar, 0, count, flush);
        }

        public abstract int GetBytes(char[] chars, int charIndex, int charCount, byte[] bytes, int byteIndex, bool flush);

        public virtual unsafe int GetBytes(char* chars, int charCount, byte* bytes, int byteCount, bool flush)
        {
            ArgumentNullException.ThrowIfNull(bytes);
            ArgumentNullException.ThrowIfNull(chars);
            ArgumentOutOfRangeException.ThrowIfNegative(charCount);
            ArgumentOutOfRangeException.ThrowIfNegative(byteCount);

            char[] arrChar = new char[charCount];
            for (int index = 0; index < charCount; index++)
            {
                arrChar[index] = chars[index];
            }

            byte[] arrByte = new byte[byteCount];
            int result = GetBytes(arrChar, 0, charCount, arrByte, 0, flush);
            if (result < byteCount)
            {
                byteCount = result;
            }

            for (int index = 0; index < byteCount; index++)
            {
                bytes[index] = arrByte[index];
            }

            return byteCount;
        }

        public virtual void Convert(char[] chars, int charIndex, int charCount, byte[] bytes, int byteIndex, int byteCount, bool flush,
                                    out int charsUsed, out int bytesUsed, out bool completed)
        {
            ArgumentNullException.ThrowIfNull(chars);
            ArgumentNullException.ThrowIfNull(bytes);
            ArgumentOutOfRangeException.ThrowIfNegative(charIndex);
            ArgumentOutOfRangeException.ThrowIfNegative(charCount);
            ArgumentOutOfRangeException.ThrowIfNegative(byteIndex);
            ArgumentOutOfRangeException.ThrowIfNegative(byteCount);

            if (chars.Length - charIndex < charCount)
            {
                throw new ArgumentOutOfRangeException(nameof(chars), SR.ArgumentOutOfRange_IndexCountBuffer);
            }

            if (bytes.Length - byteIndex < byteCount)
            {
                throw new ArgumentOutOfRangeException(nameof(bytes), SR.ArgumentOutOfRange_IndexCountBuffer);
            }

            charsUsed = charCount;

            while (charsUsed > 0)
            {
                if (GetByteCount(chars, charIndex, charsUsed, flush) <= byteCount)
                {
                    bytesUsed = GetBytes(chars, charIndex, charsUsed, bytes, byteIndex, flush);
                    completed = charsUsed == charCount;
                    return;
                }

                flush = false;
                charsUsed /= 2;
            }

            throw new ArgumentException(SR.Argument_ConversionOverflow);
        }

        public virtual unsafe void Convert(char* chars, int charCount, byte* bytes, int byteCount, bool flush,
                                           out int charsUsed, out int bytesUsed, out bool completed)
        {
            ArgumentNullException.ThrowIfNull(bytes);
            ArgumentNullException.ThrowIfNull(chars);
            ArgumentOutOfRangeException.ThrowIfNegative(charCount);
            ArgumentOutOfRangeException.ThrowIfNegative(byteCount);

            charsUsed = charCount;

            while (charsUsed > 0)
            {
                if (GetByteCount(chars, charsUsed, flush) <= byteCount)
                {
                    bytesUsed = GetBytes(chars, charsUsed, bytes, byteCount, flush);
                    completed = charsUsed == charCount;
                    return;
                }

                flush = false;
                charsUsed /= 2;
            }

            throw new ArgumentException(SR.Argument_ConversionOverflow);
        }
    }
}

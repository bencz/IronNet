// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/BitConverter.cs
// (adapted for IronNet: the array members and the bit conversions of the .NET Standard 2.0 contract and of .NET; the
// span, Half and 128-bit members are left out; values are copied byte by byte, so unaligned indexes need no unaligned
// access).

using System.Runtime.CompilerServices;

namespace System
{
    // The BitConverter class contains methods for
    // converting an array of bytes to one of the base data
    // types, as well as for converting a base data type to an
    // array of bytes. The bytes are in the host's byte order, as in .NET.
    public static class BitConverter
    {
        // This field indicates the "endianness" of the architecture.
        // The value is set to true if the architecture is
        // little endian; false if it is big endian.
        public static readonly bool IsLittleEndian = IsLittleEndianCore();

        // The host's byte order, from the runtime (iron_detect_endian).
        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern bool IsLittleEndianCore();

        public static byte[] GetBytes(bool value)
        {
            return new byte[] { value ? (byte)1 : (byte)0 };
        }

        public static unsafe byte[] GetBytes(char value)
        {
            byte[] bytes = new byte[sizeof(char)];
            byte* source = (byte*)&value;
            for (int i = 0; i < bytes.Length; i++)
            {
                bytes[i] = source[i];
            }
            return bytes;
        }

        public static unsafe byte[] GetBytes(short value)
        {
            byte[] bytes = new byte[sizeof(short)];
            byte* source = (byte*)&value;
            for (int i = 0; i < bytes.Length; i++)
            {
                bytes[i] = source[i];
            }
            return bytes;
        }

        public static unsafe byte[] GetBytes(int value)
        {
            byte[] bytes = new byte[sizeof(int)];
            byte* source = (byte*)&value;
            for (int i = 0; i < bytes.Length; i++)
            {
                bytes[i] = source[i];
            }
            return bytes;
        }

        public static unsafe byte[] GetBytes(long value)
        {
            byte[] bytes = new byte[sizeof(long)];
            byte* source = (byte*)&value;
            for (int i = 0; i < bytes.Length; i++)
            {
                bytes[i] = source[i];
            }
            return bytes;
        }

        public static unsafe byte[] GetBytes(ushort value)
        {
            byte[] bytes = new byte[sizeof(ushort)];
            byte* source = (byte*)&value;
            for (int i = 0; i < bytes.Length; i++)
            {
                bytes[i] = source[i];
            }
            return bytes;
        }

        public static unsafe byte[] GetBytes(uint value)
        {
            byte[] bytes = new byte[sizeof(uint)];
            byte* source = (byte*)&value;
            for (int i = 0; i < bytes.Length; i++)
            {
                bytes[i] = source[i];
            }
            return bytes;
        }

        public static unsafe byte[] GetBytes(ulong value)
        {
            byte[] bytes = new byte[sizeof(ulong)];
            byte* source = (byte*)&value;
            for (int i = 0; i < bytes.Length; i++)
            {
                bytes[i] = source[i];
            }
            return bytes;
        }

        public static unsafe byte[] GetBytes(float value)
        {
            byte[] bytes = new byte[sizeof(float)];
            byte* source = (byte*)&value;
            for (int i = 0; i < bytes.Length; i++)
            {
                bytes[i] = source[i];
            }
            return bytes;
        }

        public static unsafe byte[] GetBytes(double value)
        {
            byte[] bytes = new byte[sizeof(double)];
            byte* source = (byte*)&value;
            for (int i = 0; i < bytes.Length; i++)
            {
                bytes[i] = source[i];
            }
            return bytes;
        }

        public static char ToChar(byte[] value, int startIndex) => unchecked((char)ToInt16(value, startIndex));

        public static unsafe short ToInt16(byte[] value, int startIndex)
        {
            CheckRange(value, startIndex, sizeof(short));
            short result;
            CopyBytes(value, startIndex, (byte*)&result, sizeof(short));
            return result;
        }

        public static unsafe int ToInt32(byte[] value, int startIndex)
        {
            CheckRange(value, startIndex, sizeof(int));
            int result;
            CopyBytes(value, startIndex, (byte*)&result, sizeof(int));
            return result;
        }

        public static unsafe long ToInt64(byte[] value, int startIndex)
        {
            CheckRange(value, startIndex, sizeof(long));
            long result;
            CopyBytes(value, startIndex, (byte*)&result, sizeof(long));
            return result;
        }

        public static ushort ToUInt16(byte[] value, int startIndex) => unchecked((ushort)ToInt16(value, startIndex));

        public static uint ToUInt32(byte[] value, int startIndex) => unchecked((uint)ToInt32(value, startIndex));

        public static ulong ToUInt64(byte[] value, int startIndex) => unchecked((ulong)ToInt64(value, startIndex));

        public static float ToSingle(byte[] value, int startIndex) => Int32BitsToSingle(ToInt32(value, startIndex));

        public static double ToDouble(byte[] value, int startIndex) => Int64BitsToDouble(ToInt64(value, startIndex));

        // The checks of .NET's array readers: a null array, an index outside it, then too few bytes after it.
        private static void CheckRange(byte[] value, int startIndex, int size)
        {
            ArgumentNullException.ThrowIfNull(value);
            if (unchecked((uint)startIndex) >= unchecked((uint)value.Length))
                throw new ArgumentOutOfRangeException(nameof(startIndex), SR.ArgumentOutOfRange_IndexMustBeLess);
            if (startIndex > value.Length - size)
                throw new ArgumentException(SR.Arg_ByteArrayTooSmallForValue, nameof(value));
        }

        private static unsafe void CopyBytes(byte[] value, int startIndex, byte* destination, int size)
        {
            for (int i = 0; i < size; i++)
            {
                destination[i] = value[startIndex + i];
            }
        }

        public static string ToString(byte[] value, int startIndex, int length)
        {
            ArgumentNullException.ThrowIfNull(value);
            if (startIndex < 0 || startIndex >= value.Length && startIndex > 0)
                throw new ArgumentOutOfRangeException(nameof(startIndex), SR.ArgumentOutOfRange_IndexMustBeLess);
            ArgumentOutOfRangeException.ThrowIfNegative(length);
            if (startIndex > value.Length - length)
                throw new ArgumentException(SR.Arg_ByteArrayTooSmallForValue, nameof(value));

            if (length == 0)
            {
                return string.Empty;
            }

            // (int.MaxValue / 3) == 715,827,882 Bytes == 699 MB
            ArgumentOutOfRangeException.ThrowIfGreaterThan(length, int.MaxValue / 3);

            const string HexDigits = "0123456789ABCDEF";
            char[] dst = new char[length * 3 - 1];
            int i = startIndex;
            int j = 0;
            byte b = value[i++];
            dst[j++] = HexDigits[b >> 4];
            dst[j++] = HexDigits[b & 0xF];
            while (i < startIndex + length)
            {
                b = value[i++];
                dst[j++] = '-';
                dst[j++] = HexDigits[b >> 4];
                dst[j++] = HexDigits[b & 0xF];
            }

            return new string(dst);
        }

        public static string ToString(byte[] value)
        {
            ArgumentNullException.ThrowIfNull(value);
            return ToString(value, 0, value.Length);
        }

        public static string ToString(byte[] value, int startIndex)
        {
            ArgumentNullException.ThrowIfNull(value);
            return ToString(value, startIndex, value.Length - startIndex);
        }

        public static bool ToBoolean(byte[] value, int startIndex)
        {
            ArgumentNullException.ThrowIfNull(value);
            if (startIndex < 0)
                throw new ArgumentOutOfRangeException(nameof(startIndex), SR.ArgumentOutOfRange_IndexMustBeLess);
            if (startIndex >= value.Length)
                throw new ArgumentOutOfRangeException(nameof(startIndex), SR.ArgumentOutOfRange_IndexMustBeLess); // differs from other overloads, which throw base ArgumentException

            return value[startIndex] != 0;
        }

        public static unsafe long DoubleToInt64Bits(double value) => *(long*)&value;

        public static unsafe double Int64BitsToDouble(long value) => *(double*)&value;

        public static unsafe int SingleToInt32Bits(float value) => *(int*)&value;

        public static unsafe float Int32BitsToSingle(int value) => *(float*)&value;

        public static unsafe ulong DoubleToUInt64Bits(double value) => *(ulong*)&value;

        public static unsafe double UInt64BitsToDouble(ulong value) => *(double*)&value;

        public static unsafe uint SingleToUInt32Bits(float value) => *(uint*)&value;

        public static unsafe float UInt32BitsToSingle(uint value) => *(float*)&value;
    }
}

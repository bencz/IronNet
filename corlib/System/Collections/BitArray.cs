// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Collections/BitArray.cs
// (adapted for IronNet: element-by-element loops instead of vectors and spans; the 32-bit words of the int[] views are
// assembled from the little-endian byte storage, so the results do not depend on the host's byte order).

using System.Diagnostics;

namespace System.Collections
{
    public sealed class BitArray : ICollection, ICloneable
    {
        private const int BitsPerInt32 = 32;
        private const int BitsPerByte = 8;

        // Bit i is bit (i % 8) of byte (i / 8); the length is a multiple of four so that the bits group in 32-bit words.
        internal byte[] _array;

        private int _bitLength;

        private int _version;

        public BitArray(int length)
            : this(length, false)
        {
        }

        public BitArray(int length, bool defaultValue)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(length);

            _array = AllocateByteArray(length);
            _bitLength = length;

            if (defaultValue)
            {
                for (int i = 0; i < _array.Length; i++)
                {
                    _array[i] = 0xFF;
                }
                ClearHighExtraBits();
            }
        }

        private void ClearHighExtraBits()
        {
            int index = _bitLength / BitsPerInt32;
            int extraBits = _bitLength % BitsPerInt32;
            if (extraBits != 0)
            {
                SetInt32(index, GetInt32(index) & ((1 << extraBits) - 1));
            }
        }

        public BitArray(byte[] bytes)
        {
            ArgumentNullException.ThrowIfNull(bytes);
            if (bytes.Length > int.MaxValue / BitsPerByte)
            {
                throw new ArgumentException(SR.Format(SR.Argument_ArrayTooLarge, BitsPerByte), nameof(bytes));
            }

            _bitLength = bytes.Length * BitsPerByte;
            _array = AllocateByteArray(_bitLength);

            Array.Copy(bytes, _array, bytes.Length);
        }

        public BitArray(bool[] values)
        {
            ArgumentNullException.ThrowIfNull(values);

            _array = AllocateByteArray(values.Length);
            _bitLength = values.Length;

            for (int i = 0; i < values.Length; i++)
            {
                if (values[i])
                {
                    _array[i / BitsPerByte] |= (byte)(1 << (i % BitsPerByte));
                }
            }
        }

        public BitArray(int[] values)
        {
            ArgumentNullException.ThrowIfNull(values);
            if (values.Length > int.MaxValue / BitsPerInt32)
            {
                throw new ArgumentException(SR.Format(SR.Argument_ArrayTooLarge, BitsPerInt32), nameof(values));
            }

            _bitLength = values.Length * BitsPerInt32;
            _array = AllocateByteArray(_bitLength);

            for (int i = 0; i < values.Length; i++)
            {
                SetInt32(i, values[i]);
            }
        }

        public BitArray(BitArray bits)
        {
            ArgumentNullException.ThrowIfNull(bits);

            _bitLength = bits._bitLength;
            _array = AllocateByteArray(_bitLength);

            Array.Copy(bits._array, _array, _array.Length);
        }

        public bool this[int index]
        {
            get => Get(index);
            set => Set(index, value);
        }

        public bool Get(int index)
        {
            if ((uint)index >= (uint)_bitLength)
            {
                ThrowArgumentOutOfRangeException(index);
            }

            return (_array[index / BitsPerByte] & (1 << (index % BitsPerByte))) != 0;
        }

        public void Set(int index, bool value)
        {
            if ((uint)index >= (uint)_bitLength)
            {
                ThrowArgumentOutOfRangeException(index);
            }

            int byteIndex = index / BitsPerByte;
            byte bitMask = (byte)(1 << (index % BitsPerByte));
            if (value)
            {
                _array[byteIndex] |= bitMask;
            }
            else
            {
                _array[byteIndex] &= (byte)~bitMask;
            }

            _version++;
        }

        public void SetAll(bool value)
        {
            int count = GetByteArrayLengthFromBitLength(_bitLength);
            for (int i = 0; i < count; i++)
            {
                _array[i] = value ? (byte)0xFF : (byte)0;
            }
            if (value)
            {
                ClearHighExtraBits();
            }

            _version++;
        }

        public BitArray And(BitArray value) => Invoke(value, 0);

        public BitArray Or(BitArray value) => Invoke(value, 1);

        public BitArray Xor(BitArray value) => Invoke(value, 2);

        public BitArray Not()
        {
            Invoke(this, 3); // argument is ignored
            ClearHighExtraBits(); // applying ~ to the last word may set extra bits we're trying to keep clear
            return this;
        }

        // operation: 0 and, 1 or, 2 xor, 3 not (value ignored); applied to whole words, as .NET does.
        private BitArray Invoke(BitArray value, int operation)
        {
            ArgumentNullException.ThrowIfNull(value);

            byte[] thisArray = _array;
            byte[] valueArray = value._array;
            int count = GetByteArrayLengthFromBitLength(Length);

            if (Length != value.Length ||
                (uint)count > (uint)thisArray.Length ||
                (uint)count > (uint)valueArray.Length)
            {
                throw new ArgumentException(SR.Arg_ArrayLengthsDiffer);
            }

            int words = RoundUpToMultipleSizeOfInt32(count);
            for (int i = 0; i < words; i++)
            {
                thisArray[i] = operation switch
                {
                    0 => (byte)(thisArray[i] & valueArray[i]),
                    1 => (byte)(thisArray[i] | valueArray[i]),
                    2 => (byte)(thisArray[i] ^ valueArray[i]),
                    _ => (byte)~thisArray[i],
                };
            }

            _version++;
            return this;
        }

        public BitArray RightShift(int count)
        {
            if (count <= 0)
            {
                ArgumentOutOfRangeException.ThrowIfNegative(count);

                _version++;
                return this;
            }

            int toIndex = 0;
            int ints = GetInt32ArrayLengthFromBitLength(_bitLength);
            if (count < _bitLength)
            {
                int fromIndex = count / BitsPerInt32;
                int shiftCount = count % BitsPerInt32;
                int extraBits = _bitLength % BitsPerInt32;
                if (shiftCount == 0)
                {
                    // For extraBits == 0 the mask must keep every bit; a shift by 32 is taken modulo 32.
                    uint mask = uint.MaxValue >> (BitsPerInt32 - extraBits);
                    SetInt32(ints - 1, GetInt32(ints - 1) & (int)mask);

                    for (int i = fromIndex; i < ints; i++)
                    {
                        SetInt32(i - fromIndex, GetInt32(i));
                    }
                    toIndex = ints - fromIndex;
                }
                else
                {
                    int lastIndex = ints - 1;

                    while (fromIndex < lastIndex)
                    {
                        uint right = (uint)GetInt32(fromIndex) >> shiftCount;
                        int left = GetInt32(++fromIndex) << (BitsPerInt32 - shiftCount);
                        SetInt32(toIndex++, left | (int)right);
                    }

                    uint mask = uint.MaxValue >> (BitsPerInt32 - extraBits);
                    mask &= (uint)GetInt32(fromIndex);
                    SetInt32(toIndex++, (int)(mask >> shiftCount));
                }
            }

            for (int i = toIndex; i < ints; i++)
            {
                SetInt32(i, 0);
            }
            _version++;
            return this;
        }

        public BitArray LeftShift(int count)
        {
            if (count <= 0)
            {
                ArgumentOutOfRangeException.ThrowIfNegative(count);

                _version++;
                return this;
            }

            int lengthToClear;
            if (count < _bitLength)
            {
                int lastIndex = (_bitLength - 1) / BitsPerInt32;

                lengthToClear = count / BitsPerInt32;
                int shiftCount = count % BitsPerInt32;

                if (shiftCount == 0)
                {
                    for (int i = lastIndex - lengthToClear; i >= 0; i--)
                    {
                        SetInt32(i + lengthToClear, GetInt32(i));
                    }
                }
                else
                {
                    int fromindex = lastIndex - lengthToClear;

                    while (fromindex > 0)
                    {
                        int left = GetInt32(fromindex) << shiftCount;
                        uint right = (uint)GetInt32(--fromindex) >> (BitsPerInt32 - shiftCount);
                        SetInt32(lastIndex, left | (int)right);
                        lastIndex--;
                    }
                    SetInt32(lastIndex, GetInt32(fromindex) << shiftCount);
                }
            }
            else
            {
                lengthToClear = GetInt32ArrayLengthFromBitLength(_bitLength); // Clear all
            }

            for (int i = 0; i < lengthToClear; i++)
            {
                SetInt32(i, 0);
            }
            _version++;
            return this;
        }

        public int Length
        {
            get => _bitLength;
            set
            {
                ArgumentOutOfRangeException.ThrowIfNegative(value);

                int newByteLength = GetAlignedByteArrayLength(value);
                if (newByteLength > _array.Length)
                {
                    Array.Resize(ref _array, newByteLength);
                }
                else
                {
                    int currentByteLength = GetByteArrayLengthFromBitLength(_bitLength);
                    if (newByteLength > currentByteLength)
                    {
                        Array.Clear(_array, currentByteLength, _array.Length - currentByteLength);
                    }
                    else
                    {
                        // If we'll be shrinking by a significant amount, re-allocate to avoid wasting too much space.
                        const int ShrinkThreshold = 1024;
                        if (newByteLength < _array.Length - ShrinkThreshold)
                        {
                            Array.Resize(ref _array, newByteLength);
                        }
                    }
                }

                _bitLength = value;
                ClearHighExtraBits();

                _version++;
            }
        }

        public void CopyTo(Array array, int index)
        {
            ArgumentNullException.ThrowIfNull(array);
            ArgumentOutOfRangeException.ThrowIfNegative(index);

            if (array.Rank != 1)
            {
                throw new ArgumentException(SR.Arg_RankMultiDimNotSupported, nameof(array));
            }

            if (array is int[] intArray)
            {
                int intLength = GetInt32ArrayLengthFromBitLength(_bitLength);

                if (array.Length - index < intLength)
                {
                    throw new ArgumentException(SR.Argument_InvalidOffLen);
                }

                for (int i = 0; i < intLength; i++)
                {
                    intArray[index + i] = GetInt32(i);
                }

                int extraBits = _bitLength % BitsPerInt32;
                if (intLength > 0 && extraBits != 0)
                {
                    intArray[index + intLength - 1] &= (1 << extraBits) - 1;
                }
            }
            else if (array is byte[] byteArray)
            {
                int byteLength = GetByteArrayLengthFromBitLength(_bitLength);

                if ((array.Length - index) < byteLength)
                {
                    throw new ArgumentException(SR.Argument_InvalidOffLen);
                }

                if (byteLength > 0)
                {
                    Array.Copy(_array, 0, byteArray, index, byteLength);

                    int extraBits = _bitLength % BitsPerByte;
                    if (extraBits != 0)
                    {
                        byteArray[index + byteLength - 1] = (byte)(_array[byteLength - 1] & ((1 << extraBits) - 1));
                    }
                }
            }
            else if (array is bool[] boolArray)
            {
                if (boolArray.Length - index < _bitLength)
                {
                    throw new ArgumentException(SR.Argument_InvalidOffLen);
                }

                for (int i = 0; i < _bitLength; i++)
                {
                    boolArray[index + i] = (_array[i / BitsPerByte] & (1 << (i % BitsPerByte))) != 0;
                }
            }
            else
            {
                throw new ArgumentException(SR.Arg_BitArrayTypeUnsupported, nameof(array));
            }
        }

        public int Count => _bitLength;

        public object SyncRoot => this;

        public bool IsSynchronized => false;

        public bool IsReadOnly => false;

        public object Clone() => new BitArray(this);

        public IEnumerator GetEnumerator() => new BitArrayEnumeratorSimple(this);

        // The 32-bit word index of the bits, little-endian in the byte storage.
        private int GetInt32(int index)
        {
            int i = index * sizeof(int);
            return _array[i] | (_array[i + 1] << 8) | (_array[i + 2] << 16) | (_array[i + 3] << 24);
        }

        private void SetInt32(int index, int value)
        {
            int i = index * sizeof(int);
            _array[i] = (byte)value;
            _array[i + 1] = (byte)(value >> 8);
            _array[i + 2] = (byte)(value >> 16);
            _array[i + 3] = (byte)(value >> 24);
        }

        private static int GetInt32ArrayLengthFromBitLength(int bitLength)
        {
            Debug.Assert(bitLength >= 0);
            return (int)(((uint)bitLength + 31u) >> 5);
        }

        internal static int GetByteArrayLengthFromBitLength(int bitLength)
        {
            Debug.Assert(bitLength >= 0);
            return (int)(((uint)bitLength + 7u) >> 3);
        }

        private static int RoundUpToMultipleSizeOfInt32(int value) =>
            (value + (sizeof(int) - 1)) & ~(sizeof(int) - 1);

        private static int GetAlignedByteArrayLength(int bitLength) =>
            RoundUpToMultipleSizeOfInt32(GetByteArrayLengthFromBitLength(bitLength));

        private static byte[] AllocateByteArray(int bitLength)
        {
            int byteLength = GetAlignedByteArrayLength(bitLength);
            return bitLength != 0 ? new byte[byteLength] : Array.Empty<byte>();
        }

        private static void ThrowArgumentOutOfRangeException(int index) =>
            throw new ArgumentOutOfRangeException(nameof(index), index, SR.ArgumentOutOfRange_IndexMustBeLess);

        private sealed class BitArrayEnumeratorSimple : IEnumerator, ICloneable
        {
            private static readonly object s_boxedTrue = true;
            private static readonly object s_boxedFalse = false;

            private readonly BitArray _bitArray;
            private readonly int _version;
            private int _index;
            private object _currentElement = s_boxedFalse;

            internal BitArrayEnumeratorSimple(BitArray bitArray)
            {
                _bitArray = bitArray;
                _index = -1;
                _version = bitArray._version;
            }

            public object Clone() => MemberwiseClone();

            public bool MoveNext()
            {
                if (_version != _bitArray._version)
                {
                    throw new InvalidOperationException(SR.InvalidOperation_EnumFailedVersion);
                }

                if (_index < (_bitArray._bitLength - 1))
                {
                    _index++;
                    _currentElement = _bitArray.Get(_index) ? s_boxedTrue : s_boxedFalse;
                    return true;
                }

                _index = _bitArray._bitLength;
                return false;
            }

            public object Current
            {
                get
                {
                    if ((uint)_index >= (uint)_bitArray._bitLength)
                    {
                        throw GetInvalidOperationException(_index);
                    }

                    return _currentElement;
                }
            }

            public void Reset()
            {
                if (_version != _bitArray._version)
                {
                    throw new InvalidOperationException(SR.InvalidOperation_EnumFailedVersion);
                }

                _index = -1;
            }

            private InvalidOperationException GetInvalidOperationException(int index)
            {
                if (index == -1)
                {
                    return new InvalidOperationException(SR.InvalidOperation_EnumNotStarted);
                }
                else
                {
                    Debug.Assert(index >= _bitArray._bitLength);
                    return new InvalidOperationException(SR.InvalidOperation_EnumEnded);
                }
            }
        }
    }
}

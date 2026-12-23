// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/Common/src/System/Collections/Generic/BitHelper.cs
// (adapted for IronNet: the bits live in an int array instead of a span).

using System.Diagnostics;

namespace System.Collections.Generic
{
    internal readonly struct BitHelper
    {
        private const int IntSize = sizeof(int) * 8;
        private readonly int[] _bits;

        internal BitHelper(int[] bits)
        {
            _bits = bits;
        }

        internal void MarkBit(int bitPosition)
        {
            Debug.Assert(bitPosition >= 0);

            uint bitArrayIndex = (uint)bitPosition / IntSize;
            if (bitArrayIndex < (uint)_bits.Length)
            {
                _bits[(int)bitArrayIndex] |= (1 << (int)((uint)bitPosition % IntSize));
            }
        }

        internal bool IsMarked(int bitPosition)
        {
            Debug.Assert(bitPosition >= 0);

            uint bitArrayIndex = (uint)bitPosition / IntSize;
            return
                bitArrayIndex < (uint)_bits.Length &&
                (_bits[(int)bitArrayIndex] & (1 << ((int)((uint)bitPosition % IntSize)))) != 0;
        }

        internal static int ToIntArrayLength(int n) => n > 0 ? ((n - 1) / IntSize + 1) : 0;
    }
}

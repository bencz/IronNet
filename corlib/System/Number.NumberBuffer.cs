// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/Common/src/System/Number.NumberBuffer.cs
// (adapted for IronNet: a class over a byte array instead of a ref struct over a span).

namespace System
{
    internal static partial class Number
    {
        // One additional byte per length for the terminating zero.
        internal const int DecimalNumberBufferLength = 29 + 1 + 1;
        internal const int DoubleNumberBufferLength = 767 + 1 + 1;
        internal const int Int32NumberBufferLength = 10 + 1;
        internal const int Int64NumberBufferLength = 19 + 1;
        internal const int SingleNumberBufferLength = 112 + 1 + 1;
        internal const int UInt32NumberBufferLength = 10 + 1;
        internal const int UInt64NumberBufferLength = 20 + 1;

        // A decimal number as ASCII digits: value = 0.Digits * 10^Scale, the digit string ending at a zero byte.
        internal sealed class NumberBuffer
        {
            public int DigitsCount;
            public int Scale;
            public bool IsNegative;
            public bool HasNonZeroTail;
            public NumberBufferKind Kind;
            public readonly byte[] Digits;

            public NumberBuffer(NumberBufferKind kind, int digitsLength)
            {
                Kind = kind;
                Digits = new byte[digitsLength];
            }
        }

        internal enum NumberBufferKind : byte
        {
            Unknown = 0,
            Integer = 1,
            Decimal = 2,
            FloatingPoint = 3,
        }
    }
}

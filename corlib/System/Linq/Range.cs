// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Linq/src/System/Linq/Range.cs

using System.Collections.Generic;
using System.Diagnostics;

namespace System.Linq
{
    public static partial class Enumerable
    {
        public static IEnumerable<int> Range(int start, int count)
        {
            long max = ((long)start) + count - 1;
            if (count < 0 || max > int.MaxValue)
            {
                ThrowHelper.ThrowArgumentOutOfRangeException(ExceptionArgument.count);
            }

            if (count == 0)
            {
                return [];
            }

            return new RangeIterator(start, start + count);
        }

        private sealed partial class RangeIterator : Iterator<int>
        {
            private readonly int _start;
            private readonly int _endExclusive;

            public RangeIterator(int start, int endExclusive)
            {
                Debug.Assert(checked((int)(endExclusive - start)) >= 0);
                _start = start;
                _endExclusive = endExclusive;
            }

            private int CountForDebugger => (_endExclusive - _start);

            private protected override Iterator<int> Clone() => new RangeIterator(_start, _endExclusive);

            public override bool MoveNext()
            {
                switch (_state)
                {
                    case 1:
                        Debug.Assert(_start != _endExclusive);
                        _current = _start;
                        _state = 2;
                        return true;

                    case 2:
                        if (++_current == _endExclusive)
                        {
                            break;
                        }

                        return true;
                }

                _state = -1;
                return false;
            }

            public override void Dispose()
            {
                _state = -1; // Don't reset current
            }
        }

        private static void FillIncrementing(ArrayView<int> destination, int value)
        {
            for (int i = 0; i < destination.Length; i++)
            {
                destination[i] = value++;
            }
        }
    }
}

// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Linq/src/System/Linq/Range.SpeedOpt.cs

using System.Collections.Generic;

namespace System.Linq
{
    public static partial class Enumerable
    {
        private sealed partial class RangeIterator : IList<int>, IReadOnlyList<int>
        {
            public override IEnumerable<TResult> Select<TResult>(Func<int, TResult> selector)
            {
                return new RangeSelectIterator<TResult>(_start, _endExclusive, selector);
            }

            public override int[] ToArray()
            {
                int start = _start;
                int[] array = new int[Count];
                FillIncrementing(array, start);
                return array;
            }

            public override List<int> ToList()
            {
                int start = _start;
                int count = _endExclusive - start;
                List<int> list = new List<int>(count);
                FillIncrementing(SetCountAndGetSpan(list, count), start);
                return list;
            }

            public void CopyTo(int[] array, int arrayIndex) =>
                FillIncrementing(new ArrayView<int>(array, arrayIndex, Count), _start);

            public override int GetCount(bool onlyIfCheap) => Count;

            public int Count => (_endExclusive - _start);

            public override Iterator<int> Skip(int count) =>
                count >= Count ? null :
                new RangeIterator(_start + (count), _endExclusive);

            public override Iterator<int> Take(int count) =>
                count >= Count ? this :
                new RangeIterator(_start, _start + (count));

            public override int TryGetElementAt(int index, out bool found)
            {
                if ((uint)index < (uint)Count)
                {
                    found = true;
                    return _start + (index);
                }

                found = false;
                return 0;
            }

            public override int TryGetFirst(out bool found)
            {
                found = true;
                return _start;
            }

            public override int TryGetLast(out bool found)
            {
                found = true;
                return _endExclusive - 1;
            }

            public override bool Contains(int item) =>
                (uint)(item - _start) < (uint)Count;

            public int IndexOf(int item)
            {
                uint index = (uint)(item - _start);
                if (index < (uint)Count)
                {
                    return (int)index;
                }

                return -1;
            }

            public int this[int index]
            {
                get
                {
                    if ((uint)index >= (uint)Count)
                    {
                        ThrowHelper.ThrowArgumentOutOfRangeException(ExceptionArgument.index);
                    }

                    return _start + (index);
                }
                set => ThrowHelper.ThrowNotSupportedException();
            }

            public bool IsReadOnly => true;

            void ICollection<int>.Add(int item) => ThrowHelper.ThrowNotSupportedException();
            void ICollection<int>.Clear() => ThrowHelper.ThrowNotSupportedException();
            void IList<int>.Insert(int index, int item) => ThrowHelper.ThrowNotSupportedException();
            bool ICollection<int>.Remove(int item) => ThrowHelper.ThrowNotSupportedException_Boolean();
            void IList<int>.RemoveAt(int index) => ThrowHelper.ThrowNotSupportedException();
        }
    }
}

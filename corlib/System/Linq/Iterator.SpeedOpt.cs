// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Linq/src/System/Linq/Iterator.SpeedOpt.cs

using System.Collections.Generic;

namespace System.Linq
{
    public static partial class Enumerable
    {
        private abstract partial class Iterator<TSource>
        {
            public abstract TSource[] ToArray();

            public abstract List<TSource> ToList();

            public abstract int GetCount(bool onlyIfCheap);

            public virtual Iterator<TSource> Skip(int count) => new IEnumerableSkipTakeIterator<TSource>(this, count, -1);

            public virtual Iterator<TSource> Take(int count) => new IEnumerableSkipTakeIterator<TSource>(this, 0, count - 1);

            public virtual TSource TryGetElementAt(int index, out bool found) =>
                index == 0 ? TryGetFirst(out found) :
                TryGetElementAtNonIterator(this, index, out found);

            public virtual TSource TryGetFirst(out bool found) => TryGetFirstNonIterator(this, out found);

            public virtual TSource TryGetLast(out bool found) => TryGetLastNonIterator(this, out found);

            public virtual bool Contains(TSource value) => ContainsIterate(this, value, null);
        }
    }
}

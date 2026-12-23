// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Linq/src/System/Linq/Enumerable.cs

using System.Collections.Generic;

namespace System.Linq
{
    public static partial class Enumerable
    {
        public static IEnumerable<TSource> AsEnumerable<TSource>(this IEnumerable<TSource> source) => source;

        public static IEnumerable<TResult> Empty<TResult>() =>
            Array.Empty<TResult>(); // explicitly not using [] in case the compiler ever changed to using Enumerable.Empty

        private static bool IsEmptyArray<TSource>(IEnumerable<TSource> source) =>
            source is TSource[] { Length: 0 };

        // CollectionsMarshal.SetCount followed by CollectionsMarshal.AsSpan.
        internal static ArrayView<T> SetCountAndGetSpan<T>(List<T> list, int count)
        {
            if (count > list.Capacity)
            {
                list.Grow(count);
            }
            else if (count < list._size)
            {
                Array.Clear(list._items, count, list._size - count);
            }

            list._version++;
            list._size = count;
            return new ArrayView<T>(list);
        }

        // Arrays and lists expose their elements directly (the span of .NET's TryGetSpan); the exact type is compared, as
        // .NET does, so a covariant array such as a string[] seen as IEnumerable<object> takes the enumerator path.
        internal static bool TryGetSpan<TSource>(this IEnumerable<TSource> source, out ArrayView<TSource> span)
        {
            bool result = true;
            if (source.GetType() == typeof(TSource[]))
            {
                span = (TSource[])source;
            }
            else if (source.GetType() == typeof(List<TSource>))
            {
                span = new ArrayView<TSource>((List<TSource>)source);
            }
            else
            {
                span = default;
                result = false;
            }

            return result;
        }
    }
}

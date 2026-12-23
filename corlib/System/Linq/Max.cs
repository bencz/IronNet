// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Linq/src/System/Linq/Max.cs, MaxMin.cs
// (adapted for IronNet: the generic-math helpers are instantiated per type, without vectorized paths).

using System.Collections.Generic;

namespace System.Linq
{
    public static partial class Enumerable
    {
        public static int Max(this IEnumerable<int> source) => MaxIntegerCore(source);

        private static int MaxIntegerCore(this IEnumerable<int> source)
        {
            int value;

            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            using IEnumerator<int> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            value = e.Current;
            while (e.MoveNext())
            {
                int x = e.Current;
                if (x > value)
                {
                    value = x;
                }
            }

            return value;
        }

        public static long Max(this IEnumerable<long> source) => MaxIntegerCore(source);

        private static long MaxIntegerCore(this IEnumerable<long> source)
        {
            long value;

            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            using IEnumerator<long> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            value = e.Current;
            while (e.MoveNext())
            {
                long x = e.Current;
                if (x > value)
                {
                    value = x;
                }
            }

            return value;
        }

        public static int? Max(this IEnumerable<int?> source) => MaxIntegerCore(source);

        private static int? MaxIntegerCore(this IEnumerable<int?> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            int? value = null;
            using IEnumerator<int?> e = source.GetEnumerator();
            do
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                value = e.Current;
            }
            while (!value.HasValue);

            int valueVal = value.GetValueOrDefault();
            if (valueVal >= 0)
            {
                // To avoid having to check cur.HasValue every iteration of the loop,
                // we special-case the circumstance where the first value we found
                // is >= 0.  We can then compare its value against the value stored in
                // all subsequent nullables, regardless of whether they're null or not,
                // because if they are null, the value will be 0 and the comparison will
                // still be accurate.
                while (e.MoveNext())
                {
                    int? cur = e.Current;
                    int x = cur.GetValueOrDefault();
                    if (x > valueVal)
                    {
                        valueVal = x;
                        value = cur;
                    }
                }
            }
            else
            {
                while (e.MoveNext())
                {
                    int? cur = e.Current;
                    int x = cur.GetValueOrDefault();

                    // Do not replace & with &&. The branch prediction cost outweighs the extra operation
                    // unless nulls either never happen or always happen.
                    if (cur.HasValue & x > valueVal)
                    {
                        valueVal = x;
                        value = cur;
                    }
                }
            }

            return value;
        }

        public static long? Max(this IEnumerable<long?> source) => MaxIntegerCore(source);

        private static long? MaxIntegerCore(this IEnumerable<long?> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            long? value = null;
            using IEnumerator<long?> e = source.GetEnumerator();
            do
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                value = e.Current;
            }
            while (!value.HasValue);

            long valueVal = value.GetValueOrDefault();
            if (valueVal >= 0)
            {
                // To avoid having to check cur.HasValue every iteration of the loop,
                // we special-case the circumstance where the first value we found
                // is >= 0.  We can then compare its value against the value stored in
                // all subsequent nullables, regardless of whether they're null or not,
                // because if they are null, the value will be 0 and the comparison will
                // still be accurate.
                while (e.MoveNext())
                {
                    long? cur = e.Current;
                    long x = cur.GetValueOrDefault();
                    if (x > valueVal)
                    {
                        valueVal = x;
                        value = cur;
                    }
                }
            }
            else
            {
                while (e.MoveNext())
                {
                    long? cur = e.Current;
                    long x = cur.GetValueOrDefault();

                    // Do not replace & with &&. The branch prediction cost outweighs the extra operation
                    // unless nulls either never happen or always happen.
                    if (cur.HasValue & x > valueVal)
                    {
                        valueVal = x;
                        value = cur;
                    }
                }
            }

            return value;
        }

        public static float Max(this IEnumerable<float> source) => MaxFloatCore(source);

        private static float MaxFloatCore(this IEnumerable<float> source)
        {
            float value;

            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            using IEnumerator<float> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            // As described in a comment on Min(this IEnumerable<float>) NaN is ordered
            // less than all other values. We need to do explicit checks to ensure this, but
            // once we've found a value that is not NaN we need no longer worry about it,
            // so first loop until such a value is found (or not, as the case may be).
            value = e.Current;
            while (float.IsNaN(value))
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                value = e.Current;
            }

            while (e.MoveNext())
            {
                float x = e.Current;
                if (x > value)
                {
                    value = x;
                }
            }

            return value;
        }

        public static float? Max(this IEnumerable<float?> source) => MaxFloatCore(source);

        private static float? MaxFloatCore(this IEnumerable<float?> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            float? value = null;
            using IEnumerator<float?> e = source.GetEnumerator();
            do
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                value = e.Current;
            }
            while (!value.HasValue);

            float valueVal = value.GetValueOrDefault();
            while (float.IsNaN(valueVal))
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                float? cur = e.Current;
                if (cur.HasValue)
                {
                    valueVal = (value = cur).GetValueOrDefault();
                }
            }

            while (e.MoveNext())
            {
                float? cur = e.Current;
                float x = cur.GetValueOrDefault();

                // Do not replace & with &&. The branch prediction cost outweighs the extra operation
                // unless nulls either never happen or always happen.
                if (cur.HasValue & x > valueVal)
                {
                    valueVal = x;
                    value = cur;
                }
            }

            return value;
        }

        public static double Max(this IEnumerable<double> source) => MaxFloatCore(source);

        private static double MaxFloatCore(this IEnumerable<double> source)
        {
            double value;

            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            using IEnumerator<double> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            // As described in a comment on Min(this IEnumerable<double>) NaN is ordered
            // less than all other values. We need to do explicit checks to ensure this, but
            // once we've found a value that is not NaN we need no longer worry about it,
            // so first loop until such a value is found (or not, as the case may be).
            value = e.Current;
            while (double.IsNaN(value))
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                value = e.Current;
            }

            while (e.MoveNext())
            {
                double x = e.Current;
                if (x > value)
                {
                    value = x;
                }
            }

            return value;
        }

        public static double? Max(this IEnumerable<double?> source) => MaxFloatCore(source);

        private static double? MaxFloatCore(this IEnumerable<double?> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            double? value = null;
            using IEnumerator<double?> e = source.GetEnumerator();
            do
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                value = e.Current;
            }
            while (!value.HasValue);

            double valueVal = value.GetValueOrDefault();
            while (double.IsNaN(valueVal))
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                double? cur = e.Current;
                if (cur.HasValue)
                {
                    valueVal = (value = cur).GetValueOrDefault();
                }
            }

            while (e.MoveNext())
            {
                double? cur = e.Current;
                double x = cur.GetValueOrDefault();

                // Do not replace & with &&. The branch prediction cost outweighs the extra operation
                // unless nulls either never happen or always happen.
                if (cur.HasValue & x > valueVal)
                {
                    valueVal = x;
                    value = cur;
                }
            }

            return value;
        }

        public static TSource Max<TSource>(this IEnumerable<TSource> source) => Max(source, comparer: null);

        private static TSource Max<TSource>(this IEnumerable<TSource> source, IComparer<TSource> comparer)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            comparer ??= Comparer<TSource>.Default;

            // TODO https://github.com/dotnet/csharplang/discussions/6308: Update this to use generic constraint bridging if/when available.

            TSource value = default;
            using IEnumerator<TSource> e = source.GetEnumerator();
            if (value is null)
            {
                do
                {
                    if (!e.MoveNext())
                    {
                        return value;
                    }

                    value = e.Current;
                }
                while (value is null);

                while (e.MoveNext())
                {
                    TSource next = e.Current;
                    if (next is not null && comparer.Compare(next, value) > 0)
                    {
                        value = next;
                    }
                }
            }
            else
            {
                if (!e.MoveNext())
                {
                    ThrowHelper.ThrowNoElementsException();
                }

                value = e.Current;
                if (comparer == Comparer<TSource>.Default)
                {
                    while (e.MoveNext())
                    {
                        TSource next = e.Current;
                        if (Comparer<TSource>.Default.Compare(next, value) > 0)
                        {
                            value = next;
                        }
                    }
                }
                else
                {
                    while (e.MoveNext())
                    {
                        TSource next = e.Current;
                        if (comparer.Compare(next, value) > 0)
                        {
                            value = next;
                        }
                    }
                }
            }

            return value;
        }

        public static int Max<TSource>(this IEnumerable<TSource> source, Func<TSource, int> selector) => MaxIntegerCore(source, selector);

        private static int MaxIntegerCore<TSource>(this IEnumerable<TSource> source, Func<TSource, int> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            int value;
            using IEnumerator<TSource> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            value = selector(e.Current);
            while (e.MoveNext())
            {
                int x = selector(e.Current);
                if (x > value)
                {
                    value = x;
                }
            }

            return value;
        }

        public static int? Max<TSource>(this IEnumerable<TSource> source, Func<TSource, int?> selector) => MaxIntegerCore(source, selector);

        private static int? MaxIntegerCore<TSource>(this IEnumerable<TSource> source, Func<TSource, int?> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            int? value = null;
            using IEnumerator<TSource> e = source.GetEnumerator();
            do
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                value = selector(e.Current);
            }
            while (!value.HasValue);

            int valueVal = value.GetValueOrDefault();
            if (valueVal >= 0)
            {
                // We can fast-path this case where we know HasValue will
                // never affect the outcome, without constantly checking
                // if we're in such a state. Similar fast-paths could
                // be done for other cases, but as all-positive
                // or mostly-positive integer values are quite common in real-world
                // uses, it's only been done in this direction for int? and long?.
                while (e.MoveNext())
                {
                    int? cur = selector(e.Current);
                    int x = cur.GetValueOrDefault();
                    if (x > valueVal)
                    {
                        valueVal = x;
                        value = cur;
                    }
                }
            }
            else
            {
                while (e.MoveNext())
                {
                    int? cur = selector(e.Current);
                    int x = cur.GetValueOrDefault();

                    // Do not replace & with &&. The branch prediction cost outweighs the extra operation
                    // unless nulls either never happen or always happen.
                    if (cur.HasValue & x > valueVal)
                    {
                        valueVal = x;
                        value = cur;
                    }
                }
            }

            return value;
        }

        public static long Max<TSource>(this IEnumerable<TSource> source, Func<TSource, long> selector) => MaxIntegerCore(source, selector);

        private static long MaxIntegerCore<TSource>(this IEnumerable<TSource> source, Func<TSource, long> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            long value;
            using IEnumerator<TSource> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            value = selector(e.Current);
            while (e.MoveNext())
            {
                long x = selector(e.Current);
                if (x > value)
                {
                    value = x;
                }
            }

            return value;
        }

        public static long? Max<TSource>(this IEnumerable<TSource> source, Func<TSource, long?> selector) => MaxIntegerCore(source, selector);

        private static long? MaxIntegerCore<TSource>(this IEnumerable<TSource> source, Func<TSource, long?> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            long? value = null;
            using IEnumerator<TSource> e = source.GetEnumerator();
            do
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                value = selector(e.Current);
            }
            while (!value.HasValue);

            long valueVal = value.GetValueOrDefault();
            if (valueVal >= 0)
            {
                // We can fast-path this case where we know HasValue will
                // never affect the outcome, without constantly checking
                // if we're in such a state. Similar fast-paths could
                // be done for other cases, but as all-positive
                // or mostly-positive integer values are quite common in real-world
                // uses, it's only been done in this direction for int? and long?.
                while (e.MoveNext())
                {
                    long? cur = selector(e.Current);
                    long x = cur.GetValueOrDefault();
                    if (x > valueVal)
                    {
                        valueVal = x;
                        value = cur;
                    }
                }
            }
            else
            {
                while (e.MoveNext())
                {
                    long? cur = selector(e.Current);
                    long x = cur.GetValueOrDefault();

                    // Do not replace & with &&. The branch prediction cost outweighs the extra operation
                    // unless nulls either never happen or always happen.
                    if (cur.HasValue & x > valueVal)
                    {
                        valueVal = x;
                        value = cur;
                    }
                }
            }

            return value;
        }

        public static float Max<TSource>(this IEnumerable<TSource> source, Func<TSource, float> selector) => MaxFloatCore(source, selector);

        private static float MaxFloatCore<TSource>(this IEnumerable<TSource> source, Func<TSource, float> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            float value;
            using IEnumerator<TSource> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            value = selector(e.Current);
            while (float.IsNaN(value))
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                value = selector(e.Current);
            }

            while (e.MoveNext())
            {
                float x = selector(e.Current);
                if (x > value)
                {
                    value = x;
                }
            }

            return value;
        }

        public static float? Max<TSource>(this IEnumerable<TSource> source, Func<TSource, float?> selector) => MaxFloatCore(source, selector);

        private static float? MaxFloatCore<TSource>(this IEnumerable<TSource> source, Func<TSource, float?> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            float? value = null;
            using IEnumerator<TSource> e = source.GetEnumerator();
            do
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                value = selector(e.Current);
            }
            while (!value.HasValue);

            float valueVal = value.GetValueOrDefault();
            while (float.IsNaN(valueVal))
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                float? cur = selector(e.Current);
                if (cur.HasValue)
                {
                    valueVal = (value = cur).GetValueOrDefault();
                }
            }

            while (e.MoveNext())
            {
                float? cur = selector(e.Current);
                float x = cur.GetValueOrDefault();

                // Do not replace & with &&. The branch prediction cost outweighs the extra operation
                // unless nulls either never happen or always happen.
                if (cur.HasValue & x > valueVal)
                {
                    valueVal = x;
                    value = cur;
                }
            }

            return value;
        }

        public static double Max<TSource>(this IEnumerable<TSource> source, Func<TSource, double> selector) => MaxFloatCore(source, selector);

        private static double MaxFloatCore<TSource>(this IEnumerable<TSource> source, Func<TSource, double> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            double value;
            using IEnumerator<TSource> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            value = selector(e.Current);
            while (double.IsNaN(value))
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                value = selector(e.Current);
            }

            while (e.MoveNext())
            {
                double x = selector(e.Current);
                if (x > value)
                {
                    value = x;
                }
            }

            return value;
        }

        public static double? Max<TSource>(this IEnumerable<TSource> source, Func<TSource, double?> selector) => MaxFloatCore(source, selector);

        private static double? MaxFloatCore<TSource>(this IEnumerable<TSource> source, Func<TSource, double?> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            double? value = null;
            using IEnumerator<TSource> e = source.GetEnumerator();
            do
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                value = selector(e.Current);
            }
            while (!value.HasValue);

            double valueVal = value.GetValueOrDefault();
            while (double.IsNaN(valueVal))
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                double? cur = selector(e.Current);
                if (cur.HasValue)
                {
                    valueVal = (value = cur).GetValueOrDefault();
                }
            }

            while (e.MoveNext())
            {
                double? cur = selector(e.Current);
                double x = cur.GetValueOrDefault();

                // Do not replace & with &&. The branch prediction cost outweighs the extra operation
                // unless nulls either never happen or always happen.
                if (cur.HasValue & x > valueVal)
                {
                    valueVal = x;
                    value = cur;
                }
            }

            return value;
        }

        public static TResult Max<TSource, TResult>(this IEnumerable<TSource> source, Func<TSource, TResult> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            TResult value = default;
            using IEnumerator<TSource> e = source.GetEnumerator();
            if (value is null)
            {
                do
                {
                    if (!e.MoveNext())
                    {
                        return value;
                    }

                    value = selector(e.Current);
                }
                while (value is null);

                Comparer<TResult> comparer = Comparer<TResult>.Default;
                while (e.MoveNext())
                {
                    TResult x = selector(e.Current);
                    if (x is not null && comparer.Compare(x, value) > 0)
                    {
                        value = x;
                    }
                }
            }
            else
            {
                if (!e.MoveNext())
                {
                    ThrowHelper.ThrowNoElementsException();
                }

                value = selector(e.Current);
                while (e.MoveNext())
                {
                    TResult x = selector(e.Current);
                    if (Comparer<TResult>.Default.Compare(x, value) > 0)
                    {
                        value = x;
                    }
                }
            }

            return value;
        }

        public static decimal Max(this IEnumerable<decimal> source)
        {
            decimal value;

            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            using IEnumerator<decimal> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            value = e.Current;
            while (e.MoveNext())
            {
                decimal x = e.Current;
                if (x > value)
                {
                    value = x;
                }
            }

            return value;
        }

        public static decimal? Max(this IEnumerable<decimal?> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            decimal? value = null;
            using IEnumerator<decimal?> e = source.GetEnumerator();
            do
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                value = e.Current;
            }
            while (!value.HasValue);

            decimal valueVal = value.GetValueOrDefault();
            while (e.MoveNext())
            {
                decimal? cur = e.Current;
                decimal x = cur.GetValueOrDefault();
                if (cur.HasValue && x > valueVal)
                {
                    valueVal = x;
                    value = cur;
                }
            }

            return value;
        }

        public static decimal Max<TSource>(this IEnumerable<TSource> source, Func<TSource, decimal> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            decimal value;
            using IEnumerator<TSource> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            value = selector(e.Current);
            while (e.MoveNext())
            {
                decimal x = selector(e.Current);
                if (x > value)
                {
                    value = x;
                }
            }

            return value;
        }

        public static decimal? Max<TSource>(this IEnumerable<TSource> source, Func<TSource, decimal?> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            decimal? value = null;
            using IEnumerator<TSource> e = source.GetEnumerator();
            do
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                value = selector(e.Current);
            }
            while (!value.HasValue);

            decimal valueVal = value.GetValueOrDefault();
            while (e.MoveNext())
            {
                decimal? cur = selector(e.Current);
                decimal x = cur.GetValueOrDefault();
                if (cur.HasValue && x > valueVal)
                {
                    valueVal = x;
                    value = cur;
                }
            }

            return value;
        }
    }
}

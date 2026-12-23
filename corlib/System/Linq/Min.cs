// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Linq/src/System/Linq/Min.cs, MaxMin.cs
// (adapted for IronNet: the generic-math helpers are instantiated per type, without vectorized paths).

using System.Collections.Generic;

namespace System.Linq
{
    public static partial class Enumerable
    {
        public static int Min(this IEnumerable<int> source) => MinIntegerCore(source);

        private static int MinIntegerCore(this IEnumerable<int> source)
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
                if (x < value)
                {
                    value = x;
                }
            }

            return value;
        }

        public static long Min(this IEnumerable<long> source) => MinIntegerCore(source);

        private static long MinIntegerCore(this IEnumerable<long> source)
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
                if (x < value)
                {
                    value = x;
                }
            }

            return value;
        }

        public static int? Min(this IEnumerable<int?> source) => MinIntegerCore(source);

        private static int? MinIntegerCore(this IEnumerable<int?> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            int? value = null;
            using IEnumerator<int?> e = source.GetEnumerator();
            // Start off knowing that we have a non-null value (or exit here, knowing we don't)
            // so we don't have to keep testing for nullity.
            do
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                value = e.Current;
            }
            while (!value.HasValue);

            // Keep hold of the wrapped value, and do comparisons on that, rather than
            // using the lifted operation each time.
            int valueVal = value.GetValueOrDefault();
            while (e.MoveNext())
            {
                int? cur = e.Current;
                int x = cur.GetValueOrDefault();

                // Do not replace & with &&. The branch prediction cost outweighs the extra operation
                // unless nulls either never happen or always happen.
                if (cur.HasValue & x < valueVal)
                {
                    valueVal = x;
                    value = cur;
                }
            }

            return value;
        }

        public static long? Min(this IEnumerable<long?> source) => MinIntegerCore(source);

        private static long? MinIntegerCore(this IEnumerable<long?> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            long? value = null;
            using IEnumerator<long?> e = source.GetEnumerator();
            // Start off knowing that we have a non-null value (or exit here, knowing we don't)
            // so we don't have to keep testing for nullity.
            do
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                value = e.Current;
            }
            while (!value.HasValue);

            // Keep hold of the wrapped value, and do comparisons on that, rather than
            // using the lifted operation each time.
            long valueVal = value.GetValueOrDefault();
            while (e.MoveNext())
            {
                long? cur = e.Current;
                long x = cur.GetValueOrDefault();

                // Do not replace & with &&. The branch prediction cost outweighs the extra operation
                // unless nulls either never happen or always happen.
                if (cur.HasValue & x < valueVal)
                {
                    valueVal = x;
                    value = cur;
                }
            }

            return value;
        }

        public static float Min(this IEnumerable<float> source) => MinFloatCore(source);

        private static float MinFloatCore(this IEnumerable<float> source)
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

            value = e.Current;
            if (float.IsNaN(value))
            {
                return value;
            }

            while (e.MoveNext())
            {
                float x = e.Current;
                if (x < value)
                {
                    value = x;
                }

                // Normally NaN < anything is false, as is anything < NaN
                // However, this leads to some irksome outcomes in Min and Max.
                // If we use those semantics then Min(NaN, 5.0) is NaN, but
                // Min(5.0, NaN) is 5.0  To fix this, we impose a total
                // ordering where NaN is smaller than every value, including
                // negative infinity.
                // Not testing for NaN therefore isn't an option, but since we
                // can't find a smaller value, we can short-circuit.
                else if (float.IsNaN(x))
                {
                    return x;
                }
            }

            return value;
        }

        public static float? Min(this IEnumerable<float?> source) => MinFloatCore(source);

        private static float? MinFloatCore(this IEnumerable<float?> source)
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
            if (float.IsNaN(valueVal))
            {
                return value;
            }

            while (e.MoveNext())
            {
                float? cur = e.Current;
                if (cur.HasValue)
                {
                    float x = cur.GetValueOrDefault();
                    if (x < valueVal)
                    {
                        valueVal = x;
                        value = cur;
                    }
                    else if (float.IsNaN(x))
                    {
                        return cur;
                    }
                }
            }

            return value;
        }

        public static double Min(this IEnumerable<double> source) => MinFloatCore(source);

        private static double MinFloatCore(this IEnumerable<double> source)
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

            value = e.Current;
            if (double.IsNaN(value))
            {
                return value;
            }

            while (e.MoveNext())
            {
                double x = e.Current;
                if (x < value)
                {
                    value = x;
                }

                // Normally NaN < anything is false, as is anything < NaN
                // However, this leads to some irksome outcomes in Min and Max.
                // If we use those semantics then Min(NaN, 5.0) is NaN, but
                // Min(5.0, NaN) is 5.0  To fix this, we impose a total
                // ordering where NaN is smaller than every value, including
                // negative infinity.
                // Not testing for NaN therefore isn't an option, but since we
                // can't find a smaller value, we can short-circuit.
                else if (double.IsNaN(x))
                {
                    return x;
                }
            }

            return value;
        }

        public static double? Min(this IEnumerable<double?> source) => MinFloatCore(source);

        private static double? MinFloatCore(this IEnumerable<double?> source)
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
            if (double.IsNaN(valueVal))
            {
                return value;
            }

            while (e.MoveNext())
            {
                double? cur = e.Current;
                if (cur.HasValue)
                {
                    double x = cur.GetValueOrDefault();
                    if (x < valueVal)
                    {
                        valueVal = x;
                        value = cur;
                    }
                    else if (double.IsNaN(x))
                    {
                        return cur;
                    }
                }
            }

            return value;
        }

        public static TSource Min<TSource>(this IEnumerable<TSource> source) => Min(source, comparer: null);

        private static TSource Min<TSource>(this IEnumerable<TSource> source, IComparer<TSource> comparer)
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
                    if (next is not null && comparer.Compare(next, value) < 0)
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
                        if (Comparer<TSource>.Default.Compare(next, value) < 0)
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
                        if (comparer.Compare(next, value) < 0)
                        {
                            value = next;
                        }
                    }
                }
            }

            return value;
        }

        public static int Min<TSource>(this IEnumerable<TSource> source, Func<TSource, int> selector) => MinIntegerCore(source, selector);

        private static int MinIntegerCore<TSource>(this IEnumerable<TSource> source, Func<TSource, int> selector)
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
                if (x < value)
                {
                    value = x;
                }
            }

            return value;
        }

        public static int? Min<TSource>(this IEnumerable<TSource> source, Func<TSource, int?> selector) => MinIntegerCore(source, selector);

        private static int? MinIntegerCore<TSource>(this IEnumerable<TSource> source, Func<TSource, int?> selector)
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
            // Start off knowing that we've a non-null value (or exit here, knowing we don't)
            // so we don't have to keep testing for nullity.
            do
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                value = selector(e.Current);
            }
            while (!value.HasValue);

            // Keep hold of the wrapped value, and do comparisons on that, rather than
            // using the lifted operation each time.
            int valueVal = value.GetValueOrDefault();
            while (e.MoveNext())
            {
                int? cur = selector(e.Current);
                int x = cur.GetValueOrDefault();

                // Do not replace & with &&. The branch prediction cost outweighs the extra operation
                // unless nulls either never happen or always happen.
                if (cur.HasValue & x < valueVal)
                {
                    valueVal = x;
                    value = cur;
                }
            }

            return value;
        }

        public static long Min<TSource>(this IEnumerable<TSource> source, Func<TSource, long> selector) => MinIntegerCore(source, selector);

        private static long MinIntegerCore<TSource>(this IEnumerable<TSource> source, Func<TSource, long> selector)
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
                if (x < value)
                {
                    value = x;
                }
            }

            return value;
        }

        public static long? Min<TSource>(this IEnumerable<TSource> source, Func<TSource, long?> selector) => MinIntegerCore(source, selector);

        private static long? MinIntegerCore<TSource>(this IEnumerable<TSource> source, Func<TSource, long?> selector)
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
            // Start off knowing that we've a non-null value (or exit here, knowing we don't)
            // so we don't have to keep testing for nullity.
            do
            {
                if (!e.MoveNext())
                {
                    return value;
                }

                value = selector(e.Current);
            }
            while (!value.HasValue);

            // Keep hold of the wrapped value, and do comparisons on that, rather than
            // using the lifted operation each time.
            long valueVal = value.GetValueOrDefault();
            while (e.MoveNext())
            {
                long? cur = selector(e.Current);
                long x = cur.GetValueOrDefault();

                // Do not replace & with &&. The branch prediction cost outweighs the extra operation
                // unless nulls either never happen or always happen.
                if (cur.HasValue & x < valueVal)
                {
                    valueVal = x;
                    value = cur;
                }
            }

            return value;
        }

        public static float Min<TSource>(this IEnumerable<TSource> source, Func<TSource, float> selector) => MinFloatCore(source, selector);

        private static float MinFloatCore<TSource>(this IEnumerable<TSource> source, Func<TSource, float> selector)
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
            if (float.IsNaN(value))
            {
                return value;
            }

            while (e.MoveNext())
            {
                float x = selector(e.Current);
                if (x < value)
                {
                    value = x;
                }

                // Normally NaN < anything is false, as is anything < NaN
                // However, this leads to some irksome outcomes in Min and Max.
                // If we use those semantics then Min(NaN, 5.0) is NaN, but
                // Min(5.0, NaN) is 5.0  To fix this, we impose a total
                // ordering where NaN is smaller than every value, including
                // negative infinity.
                // Not testing for NaN therefore isn't an option, but since we
                // can't find a smaller value, we can short-circuit.
                else if (float.IsNaN(x))
                {
                    return x;
                }
            }

            return value;
        }

        public static float? Min<TSource>(this IEnumerable<TSource> source, Func<TSource, float?> selector) => MinFloatCore(source, selector);

        private static float? MinFloatCore<TSource>(this IEnumerable<TSource> source, Func<TSource, float?> selector)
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
            if (float.IsNaN(valueVal))
            {
                return value;
            }

            while (e.MoveNext())
            {
                float? cur = selector(e.Current);
                if (cur.HasValue)
                {
                    float x = cur.GetValueOrDefault();
                    if (x < valueVal)
                    {
                        valueVal = x;
                        value = cur;
                    }
                    else if (float.IsNaN(x))
                    {
                        return cur;
                    }
                }
            }

            return value;
        }

        public static double Min<TSource>(this IEnumerable<TSource> source, Func<TSource, double> selector) => MinFloatCore(source, selector);

        private static double MinFloatCore<TSource>(this IEnumerable<TSource> source, Func<TSource, double> selector)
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
            if (double.IsNaN(value))
            {
                return value;
            }

            while (e.MoveNext())
            {
                double x = selector(e.Current);
                if (x < value)
                {
                    value = x;
                }

                // Normally NaN < anything is false, as is anything < NaN
                // However, this leads to some irksome outcomes in Min and Max.
                // If we use those semantics then Min(NaN, 5.0) is NaN, but
                // Min(5.0, NaN) is 5.0  To fix this, we impose a total
                // ordering where NaN is smaller than every value, including
                // negative infinity.
                // Not testing for NaN therefore isn't an option, but since we
                // can't find a smaller value, we can short-circuit.
                else if (double.IsNaN(x))
                {
                    return x;
                }
            }

            return value;
        }

        public static double? Min<TSource>(this IEnumerable<TSource> source, Func<TSource, double?> selector) => MinFloatCore(source, selector);

        private static double? MinFloatCore<TSource>(this IEnumerable<TSource> source, Func<TSource, double?> selector)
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
            if (double.IsNaN(valueVal))
            {
                return value;
            }

            while (e.MoveNext())
            {
                double? cur = selector(e.Current);
                if (cur.HasValue)
                {
                    double x = cur.GetValueOrDefault();
                    if (x < valueVal)
                    {
                        valueVal = x;
                        value = cur;
                    }
                    else if (double.IsNaN(x))
                    {
                        return cur;
                    }
                }
            }

            return value;
        }

        public static TResult Min<TSource, TResult>(this IEnumerable<TSource> source, Func<TSource, TResult> selector)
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
                    if (x is not null && comparer.Compare(x, value) < 0)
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
                    if (Comparer<TResult>.Default.Compare(x, value) < 0)
                    {
                        value = x;
                    }
                }
            }

            return value;
        }

        public static decimal Min(this IEnumerable<decimal> source)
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
                if (x < value)
                {
                    value = x;
                }
            }

            return value;
        }

        public static decimal? Min(this IEnumerable<decimal?> source)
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
                if (cur.HasValue && x < valueVal)
                {
                    valueVal = x;
                    value = cur;
                }
            }

            return value;
        }

        public static decimal Min<TSource>(this IEnumerable<TSource> source, Func<TSource, decimal> selector)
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
                if (x < value)
                {
                    value = x;
                }
            }

            return value;
        }

        public static decimal? Min<TSource>(this IEnumerable<TSource> source, Func<TSource, decimal?> selector)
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
                if (cur.HasValue && x < valueVal)
                {
                    valueVal = x;
                    value = cur;
                }
            }

            return value;
        }
    }
}

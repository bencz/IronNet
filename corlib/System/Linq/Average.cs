// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Linq/src/System/Linq/Average.cs
// (adapted for IronNet: the generic-math helpers are instantiated per type, without vectorized paths).

using System.Collections.Generic;

namespace System.Linq
{
    public static partial class Enumerable
    {
        public static double Average(this IEnumerable<int> source) => AverageCore(source);

        private static double AverageCore(this IEnumerable<int> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            using IEnumerator<int> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            long sum = (long)(e.Current);
            long count = 1;
            while (e.MoveNext())
            {
                checked { sum += (long)(e.Current); }
                count++;
            }

            return (double)(sum) / (double)(count);
        }

        public static double Average(this IEnumerable<long> source) => AverageCore(source);

        private static double AverageCore(this IEnumerable<long> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            using IEnumerator<long> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            long sum = (long)(e.Current);
            long count = 1;
            while (e.MoveNext())
            {
                checked { sum += (long)(e.Current); }
                count++;
            }

            return (double)(sum) / (double)(count);
        }

        public static float Average(this IEnumerable<float> source) => (float)AverageCore(source);

        private static double AverageCore(this IEnumerable<float> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            using IEnumerator<float> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            double sum = (double)(e.Current);
            long count = 1;
            while (e.MoveNext())
            {
                checked { sum += (double)(e.Current); }
                count++;
            }

            return (double)(sum) / (double)(count);
        }

        public static double Average(this IEnumerable<double> source) => AverageCore(source);

        private static double AverageCore(this IEnumerable<double> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            using IEnumerator<double> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            double sum = (double)(e.Current);
            long count = 1;
            while (e.MoveNext())
            {
                checked { sum += (double)(e.Current); }
                count++;
            }

            return (double)(sum) / (double)(count);
        }

        public static double? Average(this IEnumerable<int?> source) => AverageCore(source);

        private static double? AverageCore(this IEnumerable<int?> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            using IEnumerator<int?> e = source.GetEnumerator();
            while (e.MoveNext())
            {
                int? value = e.Current;
                if (value.HasValue)
                {
                    long sum = (long)(value.GetValueOrDefault());
                    long count = 1;

                    while (e.MoveNext())
                    {
                        value = e.Current;
                        if (value.HasValue)
                        {
                            checked { sum += (long)(value.GetValueOrDefault()); }
                            count++;
                        }
                    }

                    return (double)(sum) / (double)(count);
                }
            }

            return null;
        }

        public static double? Average(this IEnumerable<long?> source) => AverageCore(source);

        private static double? AverageCore(this IEnumerable<long?> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            using IEnumerator<long?> e = source.GetEnumerator();
            while (e.MoveNext())
            {
                long? value = e.Current;
                if (value.HasValue)
                {
                    long sum = (long)(value.GetValueOrDefault());
                    long count = 1;

                    while (e.MoveNext())
                    {
                        value = e.Current;
                        if (value.HasValue)
                        {
                            checked { sum += (long)(value.GetValueOrDefault()); }
                            count++;
                        }
                    }

                    return (double)(sum) / (double)(count);
                }
            }

            return null;
        }

        public static float? Average(this IEnumerable<float?> source) => AverageCore(source) is double result ? (float)result : null;

        private static double? AverageCore(this IEnumerable<float?> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            using IEnumerator<float?> e = source.GetEnumerator();
            while (e.MoveNext())
            {
                float? value = e.Current;
                if (value.HasValue)
                {
                    double sum = (double)(value.GetValueOrDefault());
                    long count = 1;

                    while (e.MoveNext())
                    {
                        value = e.Current;
                        if (value.HasValue)
                        {
                            checked { sum += (double)(value.GetValueOrDefault()); }
                            count++;
                        }
                    }

                    return (double)(sum) / (double)(count);
                }
            }

            return null;
        }

        public static double? Average(this IEnumerable<double?> source) => AverageCore(source);

        private static double? AverageCore(this IEnumerable<double?> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            using IEnumerator<double?> e = source.GetEnumerator();
            while (e.MoveNext())
            {
                double? value = e.Current;
                if (value.HasValue)
                {
                    double sum = (double)(value.GetValueOrDefault());
                    long count = 1;

                    while (e.MoveNext())
                    {
                        value = e.Current;
                        if (value.HasValue)
                        {
                            checked { sum += (double)(value.GetValueOrDefault()); }
                            count++;
                        }
                    }

                    return (double)(sum) / (double)(count);
                }
            }

            return null;
        }

        public static double Average<TSource>(this IEnumerable<TSource> source, Func<TSource, int> selector) => AverageCore(source, selector);

        private static double AverageCore<TSource>(this IEnumerable<TSource> source, Func<TSource, int> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            using IEnumerator<TSource> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            long sum = (long)(selector(e.Current));
            long count = 1;

            while (e.MoveNext())
            {
                checked { sum += (long)(selector(e.Current)); }
                count++;
            }

            return (double)(sum) / (double)(count);
        }

        public static double Average<TSource>(this IEnumerable<TSource> source, Func<TSource, long> selector) => AverageCore(source, selector);

        private static double AverageCore<TSource>(this IEnumerable<TSource> source, Func<TSource, long> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            using IEnumerator<TSource> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            long sum = (long)(selector(e.Current));
            long count = 1;

            while (e.MoveNext())
            {
                checked { sum += (long)(selector(e.Current)); }
                count++;
            }

            return (double)(sum) / (double)(count);
        }

        public static float Average<TSource>(this IEnumerable<TSource> source, Func<TSource, float> selector) => (float)AverageCore(source, selector);

        private static double AverageCore<TSource>(this IEnumerable<TSource> source, Func<TSource, float> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            using IEnumerator<TSource> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            double sum = (double)(selector(e.Current));
            long count = 1;

            while (e.MoveNext())
            {
                checked { sum += (double)(selector(e.Current)); }
                count++;
            }

            return (double)(sum) / (double)(count);
        }

        public static double Average<TSource>(this IEnumerable<TSource> source, Func<TSource, double> selector) => AverageCore(source, selector);

        private static double AverageCore<TSource>(this IEnumerable<TSource> source, Func<TSource, double> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            using IEnumerator<TSource> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            double sum = (double)(selector(e.Current));
            long count = 1;

            while (e.MoveNext())
            {
                checked { sum += (double)(selector(e.Current)); }
                count++;
            }

            return (double)(sum) / (double)(count);
        }

        public static double? Average<TSource>(this IEnumerable<TSource> source, Func<TSource, int?> selector) => AverageCore(source, selector);

        private static double? AverageCore<TSource>(this IEnumerable<TSource> source, Func<TSource, int?> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            using IEnumerator<TSource> e = source.GetEnumerator();
            while (e.MoveNext())
            {
                int? value = selector(e.Current);
                if (value.HasValue)
                {
                    long sum = (long)(value.GetValueOrDefault());
                    long count = 1;

                    while (e.MoveNext())
                    {
                        value = selector(e.Current);
                        if (value.HasValue)
                        {
                            checked { sum += (long)(value.GetValueOrDefault()); }
                            count++;
                        }
                    }

                    return (double)(sum) / (double)(count);
                }
            }

            return null;
        }

        public static double? Average<TSource>(this IEnumerable<TSource> source, Func<TSource, long?> selector) => AverageCore(source, selector);

        private static double? AverageCore<TSource>(this IEnumerable<TSource> source, Func<TSource, long?> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            using IEnumerator<TSource> e = source.GetEnumerator();
            while (e.MoveNext())
            {
                long? value = selector(e.Current);
                if (value.HasValue)
                {
                    long sum = (long)(value.GetValueOrDefault());
                    long count = 1;

                    while (e.MoveNext())
                    {
                        value = selector(e.Current);
                        if (value.HasValue)
                        {
                            checked { sum += (long)(value.GetValueOrDefault()); }
                            count++;
                        }
                    }

                    return (double)(sum) / (double)(count);
                }
            }

            return null;
        }

        public static float? Average<TSource>(this IEnumerable<TSource> source, Func<TSource, float?> selector) => AverageCore(source, selector) is double result ? (float)result : null;

        private static double? AverageCore<TSource>(this IEnumerable<TSource> source, Func<TSource, float?> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            using IEnumerator<TSource> e = source.GetEnumerator();
            while (e.MoveNext())
            {
                float? value = selector(e.Current);
                if (value.HasValue)
                {
                    double sum = (double)(value.GetValueOrDefault());
                    long count = 1;

                    while (e.MoveNext())
                    {
                        value = selector(e.Current);
                        if (value.HasValue)
                        {
                            checked { sum += (double)(value.GetValueOrDefault()); }
                            count++;
                        }
                    }

                    return (double)(sum) / (double)(count);
                }
            }

            return null;
        }

        public static double? Average<TSource>(this IEnumerable<TSource> source, Func<TSource, double?> selector) => AverageCore(source, selector);

        private static double? AverageCore<TSource>(this IEnumerable<TSource> source, Func<TSource, double?> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            using IEnumerator<TSource> e = source.GetEnumerator();
            while (e.MoveNext())
            {
                double? value = selector(e.Current);
                if (value.HasValue)
                {
                    double sum = (double)(value.GetValueOrDefault());
                    long count = 1;

                    while (e.MoveNext())
                    {
                        value = selector(e.Current);
                        if (value.HasValue)
                        {
                            checked { sum += (double)(value.GetValueOrDefault()); }
                            count++;
                        }
                    }

                    return (double)(sum) / (double)(count);
                }
            }

            return null;
        }

        public static decimal Average(this IEnumerable<decimal> source) => AverageCore(source);

        private static decimal AverageCore(this IEnumerable<decimal> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            using IEnumerator<decimal> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            decimal sum = (decimal)(e.Current);
            long count = 1;
            while (e.MoveNext())
            {
                checked { sum += (decimal)(e.Current); }
                count++;
            }

            return (decimal)(sum) / (decimal)(count);
        }

        public static decimal? Average(this IEnumerable<decimal?> source) => AverageCore(source);

        private static decimal? AverageCore(this IEnumerable<decimal?> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            using IEnumerator<decimal?> e = source.GetEnumerator();
            while (e.MoveNext())
            {
                decimal? value = e.Current;
                if (value.HasValue)
                {
                    decimal sum = (decimal)(value.GetValueOrDefault());
                    long count = 1;

                    while (e.MoveNext())
                    {
                        value = e.Current;
                        if (value.HasValue)
                        {
                            checked { sum += (decimal)(value.GetValueOrDefault()); }
                            count++;
                        }
                    }

                    return (decimal)(sum) / (decimal)(count);
                }
            }

            return null;
        }

        public static decimal Average<TSource>(this IEnumerable<TSource> source, Func<TSource, decimal> selector) => AverageCore(source, selector);

        private static decimal AverageCore<TSource>(this IEnumerable<TSource> source, Func<TSource, decimal> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            using IEnumerator<TSource> e = source.GetEnumerator();
            if (!e.MoveNext())
            {
                ThrowHelper.ThrowNoElementsException();
            }

            decimal sum = (decimal)(selector(e.Current));
            long count = 1;

            while (e.MoveNext())
            {
                checked { sum += (decimal)(selector(e.Current)); }
                count++;
            }

            return (decimal)(sum) / (decimal)(count);
        }

        public static decimal? Average<TSource>(this IEnumerable<TSource> source, Func<TSource, decimal?> selector) => AverageCore(source, selector);

        private static decimal? AverageCore<TSource>(this IEnumerable<TSource> source, Func<TSource, decimal?> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            using IEnumerator<TSource> e = source.GetEnumerator();
            while (e.MoveNext())
            {
                decimal? value = selector(e.Current);
                if (value.HasValue)
                {
                    decimal sum = (decimal)(value.GetValueOrDefault());
                    long count = 1;

                    while (e.MoveNext())
                    {
                        value = selector(e.Current);
                        if (value.HasValue)
                        {
                            checked { sum += (decimal)(value.GetValueOrDefault()); }
                            count++;
                        }
                    }

                    return (decimal)(sum) / (decimal)(count);
                }
            }

            return null;
        }
    }
}

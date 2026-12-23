// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Linq/src/System/Linq/Sum.cs
// (adapted for IronNet: the generic-math helpers are instantiated per type, without vectorized paths).

using System.Collections.Generic;

namespace System.Linq
{
    public static partial class Enumerable
    {
        public static int Sum(this IEnumerable<int> source) => SumCore(source);

        private static int SumCore(this IEnumerable<int> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            int sum = 0;
            foreach (int value in source)
            {
                checked { sum += (int)(value); }
            }

            return sum;
        }

        public static long Sum(this IEnumerable<long> source) => SumCore(source);

        private static long SumCore(this IEnumerable<long> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            long sum = 0;
            foreach (long value in source)
            {
                checked { sum += (long)(value); }
            }

            return sum;
        }

        public static float Sum(this IEnumerable<float> source) => (float)SumCore(source);

        private static double SumCore(this IEnumerable<float> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            double sum = 0;
            foreach (float value in source)
            {
                checked { sum += (double)(value); }
            }

            return sum;
        }

        public static double Sum(this IEnumerable<double> source) => SumCore(source);

        private static double SumCore(this IEnumerable<double> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            double sum = 0;
            foreach (double value in source)
            {
                checked { sum += (double)(value); }
            }

            return sum;
        }

        public static int? Sum(this IEnumerable<int?> source) => SumCore(source);

        private static int? SumCore(this IEnumerable<int?> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            int sum = 0;
            foreach (int? value in source)
            {
                if (value is not null)
                {
                    checked { sum += (int)(value.GetValueOrDefault()); }
                }
            }

            return (int)(sum);
        }

        public static long? Sum(this IEnumerable<long?> source) => SumCore(source);

        private static long? SumCore(this IEnumerable<long?> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            long sum = 0;
            foreach (long? value in source)
            {
                if (value is not null)
                {
                    checked { sum += (long)(value.GetValueOrDefault()); }
                }
            }

            return (long)(sum);
        }

        public static float? Sum(this IEnumerable<float?> source) => SumCore(source);

        private static float? SumCore(this IEnumerable<float?> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            double sum = 0;
            foreach (float? value in source)
            {
                if (value is not null)
                {
                    checked { sum += (double)(value.GetValueOrDefault()); }
                }
            }

            return (float)(sum);
        }

        public static double? Sum(this IEnumerable<double?> source) => SumCore(source);

        private static double? SumCore(this IEnumerable<double?> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            double sum = 0;
            foreach (double? value in source)
            {
                if (value is not null)
                {
                    checked { sum += (double)(value.GetValueOrDefault()); }
                }
            }

            return (double)(sum);
        }

        public static int Sum<TSource>(this IEnumerable<TSource> source, Func<TSource, int> selector) => SumCore(source, selector);

        private static int SumCore<TSource>(this IEnumerable<TSource> source, Func<TSource, int> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            int sum = 0;
            foreach (TSource value in source)
            {
                checked { sum += (int)(selector(value)); }
            }

            return (int)(sum);
        }

        public static long Sum<TSource>(this IEnumerable<TSource> source, Func<TSource, long> selector) => SumCore(source, selector);

        private static long SumCore<TSource>(this IEnumerable<TSource> source, Func<TSource, long> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            long sum = 0;
            foreach (TSource value in source)
            {
                checked { sum += (long)(selector(value)); }
            }

            return (long)(sum);
        }

        public static float Sum<TSource>(this IEnumerable<TSource> source, Func<TSource, float> selector) => SumCore(source, selector);

        private static float SumCore<TSource>(this IEnumerable<TSource> source, Func<TSource, float> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            double sum = 0;
            foreach (TSource value in source)
            {
                checked { sum += (double)(selector(value)); }
            }

            return (float)(sum);
        }

        public static double Sum<TSource>(this IEnumerable<TSource> source, Func<TSource, double> selector) => SumCore(source, selector);

        private static double SumCore<TSource>(this IEnumerable<TSource> source, Func<TSource, double> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            double sum = 0;
            foreach (TSource value in source)
            {
                checked { sum += (double)(selector(value)); }
            }

            return (double)(sum);
        }

        public static int? Sum<TSource>(this IEnumerable<TSource> source, Func<TSource, int?> selector) => SumCore(source, selector);

        private static int? SumCore<TSource>(this IEnumerable<TSource> source, Func<TSource, int?> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            int sum = 0;
            foreach (TSource item in source)
            {
                if (selector(item) is int selectedValue)
                {
                    checked { sum += (int)(selectedValue); }
                }
            }

            return (int)(sum);
        }

        public static long? Sum<TSource>(this IEnumerable<TSource> source, Func<TSource, long?> selector) => SumCore(source, selector);

        private static long? SumCore<TSource>(this IEnumerable<TSource> source, Func<TSource, long?> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            long sum = 0;
            foreach (TSource item in source)
            {
                if (selector(item) is long selectedValue)
                {
                    checked { sum += (long)(selectedValue); }
                }
            }

            return (long)(sum);
        }

        public static float? Sum<TSource>(this IEnumerable<TSource> source, Func<TSource, float?> selector) => SumCore(source, selector);

        private static float? SumCore<TSource>(this IEnumerable<TSource> source, Func<TSource, float?> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            double sum = 0;
            foreach (TSource item in source)
            {
                if (selector(item) is float selectedValue)
                {
                    checked { sum += (double)(selectedValue); }
                }
            }

            return (float)(sum);
        }

        public static double? Sum<TSource>(this IEnumerable<TSource> source, Func<TSource, double?> selector) => SumCore(source, selector);

        private static double? SumCore<TSource>(this IEnumerable<TSource> source, Func<TSource, double?> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            double sum = 0;
            foreach (TSource item in source)
            {
                if (selector(item) is double selectedValue)
                {
                    checked { sum += (double)(selectedValue); }
                }
            }

            return (double)(sum);
        }

        public static decimal Sum(this IEnumerable<decimal> source) => SumCore(source);

        private static decimal SumCore(this IEnumerable<decimal> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            decimal sum = 0;
            foreach (decimal value in source)
            {
                checked { sum += (decimal)(value); }
            }

            return sum;
        }

        public static decimal? Sum(this IEnumerable<decimal?> source) => SumCore(source);

        private static decimal? SumCore(this IEnumerable<decimal?> source)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            decimal sum = 0;
            foreach (decimal? value in source)
            {
                if (value is not null)
                {
                    checked { sum += (decimal)(value.GetValueOrDefault()); }
                }
            }

            return (decimal)(sum);
        }

        public static decimal Sum<TSource>(this IEnumerable<TSource> source, Func<TSource, decimal> selector) => SumCore(source, selector);

        private static decimal SumCore<TSource>(this IEnumerable<TSource> source, Func<TSource, decimal> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            decimal sum = 0;
            foreach (TSource value in source)
            {
                checked { sum += (decimal)(selector(value)); }
            }

            return (decimal)(sum);
        }

        public static decimal? Sum<TSource>(this IEnumerable<TSource> source, Func<TSource, decimal?> selector) => SumCore(source, selector);

        private static decimal? SumCore<TSource>(this IEnumerable<TSource> source, Func<TSource, decimal?> selector)
        {
            if (source is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.source);
            }

            if (selector is null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.selector);
            }

            decimal sum = 0;
            foreach (TSource item in source)
            {
                if (selector(item) is decimal selectedValue)
                {
                    checked { sum += (decimal)(selectedValue); }
                }
            }

            return (decimal)(sum);
        }
    }
}

// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0,
// src/libraries/System.Private.CoreLib/src/System/Collections/Generic/ArraySortHelper.cs (adapted for IronNet: one
// implementation over array ranges for keys alone and for keys with items, instead of spans; the default comparison
// of IComparable<TKey> keys goes to GenericArraySortHelper, as ArraySortHelper<T>.Default does).

namespace System.Collections.Generic
{
    // The sort of the default comparison, implemented by GenericArraySortHelper for keys that implement IComparable.
    internal interface IArraySortHelper<TKey, TValue>
    {
        void Sort(TKey[] keys, TValue[] values, int index, int length, IComparer<TKey> comparer);

        int BinarySearch(TKey[] array, int index, int length, TKey value);
    }

    // Introsort exactly as .NET runs it (median-of-three partition, insertion sort below 16 elements, heapsort past the
    // depth limit), so elements that compare equal end in the same order as on .NET. When values is not null, it is
    // permuted with the keys.
    internal static class ArraySortHelper<TKey, TValue>
    {
        internal const int IntrosortSizeThreshold = 16;

        // The default-comparer sort of keys that implement IComparable<TKey>, else null (CoreCLR's ArraySortHelper<T>.Default
        // chooses GenericArraySortHelper the same way).
        private static readonly IArraySortHelper<TKey, TValue> s_defaultHelper = CreateDefaultHelper();

        private static IArraySortHelper<TKey, TValue> CreateDefaultHelper()
        {
            if (!typeof(IComparable<TKey>).IsAssignableFrom(typeof(TKey)))
            {
                return null;
            }

            Type helperType = typeof(GenericArraySortHelper<,>).MakeGenericType(typeof(TKey), typeof(TValue));
            return (IArraySortHelper<TKey, TValue>)helperType.GetConstructor(Type.EmptyTypes).Invoke(null);
        }

        // Sorts with comparer, or with the default comparison when comparer is null or Comparer<TKey>.Default; values,
        // when not null, is permuted with the keys.
        internal static void Sort(TKey[] keys, TValue[] values, int index, int length, IComparer<TKey> comparer)
        {
            if (comparer == null || comparer == Comparer<TKey>.Default)
            {
                IArraySortHelper<TKey, TValue> helper = s_defaultHelper;
                if (helper != null)
                {
                    helper.Sort(keys, values, index, length, comparer);
                    return;
                }

                comparer = Comparer<TKey>.Default;
            }

            try
            {
                SortCore(keys, values, index, length, comparer.Compare);
            }
            catch (IndexOutOfRangeException)
            {
                throw new ArgumentException(SR.Format(SR.Arg_BogusIComparer, comparer));
            }
            catch (Exception e)
            {
                throw new InvalidOperationException(SR.InvalidOperation_IComparerFailed, e);
            }
        }

        internal static void Sort(TKey[] keys, TValue[] values, int index, int length, Comparison<TKey> comparer)
        {
            try
            {
                SortCore(keys, values, index, length, comparer);
            }
            catch (IndexOutOfRangeException)
            {
                throw new ArgumentException(SR.Format(SR.Arg_BogusIComparer, comparer));
            }
            catch (Exception e)
            {
                throw new InvalidOperationException(SR.InvalidOperation_IComparerFailed, e);
            }
        }

        // 2 * (floor(log2(length)) + 1), the depth past which IntroSort switches to heapsort.
        internal static int IntroSortDepthLimit(int length)
        {
            int log2 = 0;
            for (uint n = (uint)length; n > 1; n >>= 1)
            {
                log2++;
            }
            return 2 * (log2 + 1);
        }

        private static void SortCore(TKey[] keys, TValue[] values, int index, int length, Comparison<TKey> comparer)
        {
            if (length > 1)
            {
                IntroSort(keys, values, index, length, IntroSortDepthLimit(length), comparer);
            }
        }

        internal static int BinarySearch(TKey[] array, int index, int length, TKey value, IComparer<TKey> comparer)
        {
            if (comparer == null || comparer == Comparer<TKey>.Default)
            {
                IArraySortHelper<TKey, TValue> helper = s_defaultHelper;
                if (helper != null)
                {
                    return helper.BinarySearch(array, index, length, value);
                }
            }

            try
            {
                comparer = comparer ?? Comparer<TKey>.Default;
                int lo = index;
                int hi = index + length - 1;
                while (lo <= hi)
                {
                    int i = lo + ((hi - lo) >> 1);
                    int order = comparer.Compare(array[i], value);

                    if (order == 0)
                    {
                        return i;
                    }
                    if (order < 0)
                    {
                        lo = i + 1;
                    }
                    else
                    {
                        hi = i - 1;
                    }
                }

                return ~lo;
            }
            catch (Exception e)
            {
                throw new InvalidOperationException(SR.InvalidOperation_IComparerFailed, e);
            }
        }

        private static void SwapIfGreater(TKey[] keys, TValue[] values, Comparison<TKey> comparer, int i, int j)
        {
            if (comparer(keys[i], keys[j]) > 0)
            {
                Swap(keys, values, i, j);
            }
        }

        private static void Swap(TKey[] keys, TValue[] values, int i, int j)
        {
            TKey k = keys[i];
            keys[i] = keys[j];
            keys[j] = k;

            if (values != null)
            {
                TValue v = values[i];
                values[i] = values[j];
                values[j] = v;
            }
        }

        // Sorts keys[lo, lo + length).
        private static void IntroSort(TKey[] keys, TValue[] values, int lo, int length, int depthLimit, Comparison<TKey> comparer)
        {
            int partitionSize = length;
            while (partitionSize > 1)
            {
                if (partitionSize <= IntrosortSizeThreshold)
                {
                    if (partitionSize == 2)
                    {
                        SwapIfGreater(keys, values, comparer, lo, lo + 1);
                        return;
                    }

                    if (partitionSize == 3)
                    {
                        SwapIfGreater(keys, values, comparer, lo, lo + 1);
                        SwapIfGreater(keys, values, comparer, lo, lo + 2);
                        SwapIfGreater(keys, values, comparer, lo + 1, lo + 2);
                        return;
                    }

                    InsertionSort(keys, values, lo, partitionSize, comparer);
                    return;
                }

                if (depthLimit == 0)
                {
                    HeapSort(keys, values, lo, partitionSize, comparer);
                    return;
                }
                depthLimit--;

                int p = PickPivotAndPartition(keys, values, lo, partitionSize, comparer);

                IntroSort(keys, values, lo + p + 1, partitionSize - (p + 1), depthLimit, comparer);
                partitionSize = p;
            }
        }

        // Partitions keys[lo, lo + length) and returns the pivot's position relative to lo.
        private static int PickPivotAndPartition(TKey[] keys, TValue[] values, int lo, int length, Comparison<TKey> comparer)
        {
            int hi = length - 1;
            int middle = hi >> 1;

            SwapIfGreater(keys, values, comparer, lo, lo + middle);
            SwapIfGreater(keys, values, comparer, lo, lo + hi);
            SwapIfGreater(keys, values, comparer, lo + middle, lo + hi);

            TKey pivot = keys[lo + middle];
            Swap(keys, values, lo + middle, lo + hi - 1);
            int left = 0;
            int right = hi - 1;

            // .NET scans a partition through a span over it, so an inconsistent comparer that scans past it raises
            // IndexOutOfRangeException (reported as Arg_BogusIComparer).
            while (left < right)
            {
                while (true)
                {
                    left++;
                    if ((uint)left >= (uint)length)
                    {
                        throw new IndexOutOfRangeException();
                    }
                    if (comparer(keys[lo + left], pivot) >= 0)
                    {
                        break;
                    }
                }
                while (true)
                {
                    right--;
                    if ((uint)right >= (uint)length)
                    {
                        throw new IndexOutOfRangeException();
                    }
                    if (comparer(pivot, keys[lo + right]) >= 0)
                    {
                        break;
                    }
                }

                if (left >= right)
                {
                    break;
                }

                Swap(keys, values, lo + left, lo + right);
            }

            if (left != hi - 1)
            {
                Swap(keys, values, lo + left, lo + hi - 1);
            }
            return left;
        }

        private static void HeapSort(TKey[] keys, TValue[] values, int lo, int n, Comparison<TKey> comparer)
        {
            for (int i = n >> 1; i >= 1; i--)
            {
                DownHeap(keys, values, lo, i, n, comparer);
            }

            for (int i = n; i > 1; i--)
            {
                Swap(keys, values, lo, lo + i - 1);
                DownHeap(keys, values, lo, 1, i - 1, comparer);
            }
        }

        private static void DownHeap(TKey[] keys, TValue[] values, int lo, int i, int n, Comparison<TKey> comparer)
        {
            TKey d = keys[lo + i - 1];
            TValue dValue = values != null ? values[lo + i - 1] : default;
            while (i <= n >> 1)
            {
                int child = 2 * i;
                if (child < n && comparer(keys[lo + child - 1], keys[lo + child]) < 0)
                {
                    child++;
                }

                if (!(comparer(d, keys[lo + child - 1]) < 0))
                {
                    break;
                }

                keys[lo + i - 1] = keys[lo + child - 1];
                if (values != null)
                {
                    values[lo + i - 1] = values[lo + child - 1];
                }
                i = child;
            }

            keys[lo + i - 1] = d;
            if (values != null)
            {
                values[lo + i - 1] = dValue;
            }
        }

        private static void InsertionSort(TKey[] keys, TValue[] values, int lo, int length, Comparison<TKey> comparer)
        {
            for (int i = 0; i < length - 1; i++)
            {
                TKey t = keys[lo + i + 1];
                TValue tValue = values != null ? values[lo + i + 1] : default;

                int j = i;
                while (j >= 0 && comparer(t, keys[lo + j]) < 0)
                {
                    keys[lo + j + 1] = keys[lo + j];
                    if (values != null)
                    {
                        values[lo + j + 1] = values[lo + j];
                    }
                    j--;
                }

                keys[lo + j + 1] = t;
                if (values != null)
                {
                    values[lo + j + 1] = tValue;
                }
            }
        }
    }
}

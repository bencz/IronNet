// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0,
// src/libraries/System.Private.CoreLib/src/System/Collections/Generic/ArraySortHelper.cs (GenericArraySortHelper<T>,
// GenericArraySortHelper<TKey, TValue> and SortUtils; adapted for IronNet: one implementation over array ranges, whose
// keys-alone form (values null) keeps the bounded partition loops of GenericArraySortHelper<T>; LessThan and GreaterThan
// call CompareTo, which after the NaN pre-pass answers as the primitive operators do, since the operators would box
// in this interpreter; the null tests are skipped for value-type keys, which they would box too; no Half).

namespace System.Collections.Generic
{
    // Introsort through IComparable<TKey>.CompareTo, for the default comparer: the comparisons and moves of .NET, so
    // elements that compare equal end in the same order as on .NET.
    internal sealed class GenericArraySortHelper<TKey, TValue> : IArraySortHelper<TKey, TValue> where TKey : IComparable<TKey>
    {
        private readonly bool _keysCannotBeNull = typeof(TKey).IsValueType;

        public void Sort(TKey[] keys, TValue[] values, int index, int length, IComparer<TKey> comparer)
        {
            try
            {
                if (length > 1)
                {
                    // For floating point, a pre-pass moves the NaNs to the front, so the sort of the rest compares no NaN.
                    int nanCount = MoveNansToFront(keys, values, index, length);
                    if (nanCount == length)
                    {
                        return;
                    }

                    index += nanCount;
                    length -= nanCount;
                    IntroSort(keys, values, index, length, ArraySortHelper<TKey, TValue>.IntroSortDepthLimit(length));
                }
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

        public int BinarySearch(TKey[] array, int index, int length, TKey value)
        {
            try
            {
                int lo = index;
                int hi = index + length - 1;
                while (lo <= hi)
                {
                    int i = lo + ((hi - lo) >> 1);
                    int order;
                    if (IsNull(array[i]))
                    {
                        order = IsNull(value) ? 0 : -1;
                    }
                    else
                    {
                        order = array[i].CompareTo(value);
                    }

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

        private bool IsNull(TKey key) => !_keysCannotBeNull && key == null;

        // The NaN keys of keys[index, index + length), moved to its front in order (with their values); the count of them.
        private static int MoveNansToFront(TKey[] keys, TValue[] values, int index, int length)
        {
            int left = index;
            int end = index + length;
            if (keys is double[] doubles)
            {
                for (int i = index; i < end; i++)
                {
                    if (double.IsNaN(doubles[i]))
                    {
                        Swap(keys, values, left, i);
                        left++;
                    }
                }
            }
            else if (keys is float[] floats)
            {
                for (int i = index; i < end; i++)
                {
                    if (float.IsNaN(floats[i]))
                    {
                        Swap(keys, values, left, i);
                        left++;
                    }
                }
            }

            return left - index;
        }

        private void SwapIfGreater(TKey[] keys, TValue[] values, int i, int j)
        {
            if (!IsNull(keys[i]) && GreaterThan(keys[i], keys[j]))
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
        private void IntroSort(TKey[] keys, TValue[] values, int lo, int length, int depthLimit)
        {
            int partitionSize = length;
            while (partitionSize > 1)
            {
                if (partitionSize <= ArraySortHelper<TKey, TValue>.IntrosortSizeThreshold)
                {
                    if (partitionSize == 2)
                    {
                        SwapIfGreater(keys, values, lo, lo + 1);
                        return;
                    }

                    if (partitionSize == 3)
                    {
                        SwapIfGreater(keys, values, lo, lo + 1);
                        SwapIfGreater(keys, values, lo, lo + 2);
                        SwapIfGreater(keys, values, lo + 1, lo + 2);
                        return;
                    }

                    InsertionSort(keys, values, lo, partitionSize);
                    return;
                }

                if (depthLimit == 0)
                {
                    HeapSort(keys, values, lo, partitionSize);
                    return;
                }
                depthLimit--;

                int p = PickPivotAndPartition(keys, values, lo, partitionSize);

                IntroSort(keys, values, lo + p + 1, partitionSize - (p + 1), depthLimit);
                partitionSize = p;
            }
        }

        // Partitions keys[lo, lo + length) and returns the pivot's position relative to lo. Sorting keys alone, the scans
        // stop at the ends of the range (GenericArraySortHelper<T>); with values, only the scans for a null pivot do
        // (GenericArraySortHelper<TKey, TValue>), and an inconsistent CompareTo that would scan past the range raises
        // the IndexOutOfRangeException of .NET's span over the partition.
        private int PickPivotAndPartition(TKey[] keys, TValue[] values, int lo, int length)
        {
            int hi = length - 1;
            int middle = hi >> 1;

            SwapIfGreater(keys, values, lo, lo + middle);
            SwapIfGreater(keys, values, lo, lo + hi);
            SwapIfGreater(keys, values, lo + middle, lo + hi);

            TKey pivot = keys[lo + middle];
            Swap(keys, values, lo + middle, lo + hi - 1);
            int left = 0;
            int right = hi - 1;
            bool bounded = values == null;

            while (left < right)
            {
                if (IsNull(pivot))
                {
                    while (left < hi - 1 && IsNull(keys[lo + ++left]))
                    {
                    }
                    while (right > 0 && !IsNull(keys[lo + --right]))
                    {
                    }
                }
                else if (bounded)
                {
                    while (left < hi - 1 && GreaterThan(pivot, keys[lo + ++left]))
                    {
                    }
                    while (right > 0 && LessThan(pivot, keys[lo + --right]))
                    {
                    }
                }
                else
                {
                    while (true)
                    {
                        left++;
                        if ((uint)left >= (uint)length)
                        {
                            throw new IndexOutOfRangeException();
                        }
                        if (!GreaterThan(pivot, keys[lo + left]))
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
                        if (!LessThan(pivot, keys[lo + right]))
                        {
                            break;
                        }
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

        private void HeapSort(TKey[] keys, TValue[] values, int lo, int n)
        {
            for (int i = n >> 1; i >= 1; i--)
            {
                DownHeap(keys, values, lo, i, n);
            }

            for (int i = n; i > 1; i--)
            {
                Swap(keys, values, lo, lo + i - 1);
                DownHeap(keys, values, lo, 1, i - 1);
            }
        }

        private void DownHeap(TKey[] keys, TValue[] values, int lo, int i, int n)
        {
            TKey d = keys[lo + i - 1];
            TValue dValue = values != null ? values[lo + i - 1] : default;
            while (i <= n >> 1)
            {
                int child = 2 * i;
                if (child < n && (IsNull(keys[lo + child - 1]) || LessThan(keys[lo + child - 1], keys[lo + child])))
                {
                    child++;
                }

                if (IsNull(keys[lo + child - 1]) || !LessThan(d, keys[lo + child - 1]))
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

        private void InsertionSort(TKey[] keys, TValue[] values, int lo, int length)
        {
            for (int i = 0; i < length - 1; i++)
            {
                TKey t = keys[lo + i + 1];
                TValue tValue = values != null ? values[lo + i + 1] : default;

                int j = i;
                while (j >= 0 && (IsNull(t) || LessThan(t, keys[lo + j])))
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

        private static bool LessThan(TKey left, TKey right) => left.CompareTo(right) < 0;

        private static bool GreaterThan(TKey left, TKey right) => left.CompareTo(right) > 0;
    }
}

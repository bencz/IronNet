using System.Collections.Generic;

namespace System.Linq
{
    // Collects an unknown number of elements for ToArray and ToList. It stands in for .NET's SegmentedArrayBuilder
    // (stack scratch buffer plus pooled segments) with one growing array; the elements are read from the sources the
    // same way: arrays and lists are copied, anything else is enumerated.
    internal struct SegmentedArrayBuilder<T>
    {
        private T[] _items;
        private int _count;

        public int Count => _count;

        public void Dispose()
        {
        }

        public void Add(T item)
        {
            if (_items == null || _count == _items.Length)
            {
                Expand(1);
            }

            _items[_count++] = item;
        }

        public void AddRange(IEnumerable<T> source)
        {
            if (source is ICollection<T> collection && collection.Count == 0)
            {
                return;
            }

            if (Enumerable.TryGetSpan(source, out ArrayView<T> sourceSpan))
            {
                if (_items == null || _items.Length - _count < sourceSpan.Length)
                {
                    Expand(sourceSpan.Length);
                }

                sourceSpan.CopyTo(new ArrayView<T>(_items, _count, sourceSpan.Length));
                _count += sourceSpan.Length;
                return;
            }

            AddNonICollectionRangeInlined(source);
        }

        public void AddNonICollectionRange(IEnumerable<T> source) => AddNonICollectionRangeInlined(source);

        internal void AddNonICollectionRangeInlined(IEnumerable<T> source)
        {
            foreach (T item in source)
            {
                Add(item);
            }
        }

        public readonly T[] ToArray() => ToArray(0);

        public readonly List<T> ToList()
        {
            List<T> result = new List<T>(_count);
            if (_count != 0)
            {
                ToSpan(Enumerable.SetCountAndGetSpan(result, _count));
            }

            return result;
        }

        public readonly T[] ToArray(int additionalLength)
        {
            int count = checked(_count + additionalLength);
            if (count == 0)
            {
                return Array.Empty<T>();
            }

            T[] result = new T[count];
            ToSpan(result);
            return result;
        }

        public readonly void ToSpan(ArrayView<T> destination)
        {
            if (_count != 0)
            {
                new ArrayView<T>(_items, 0, _count).CopyTo(destination);
            }
        }

        private void Expand(int minimumFree)
        {
            int length = _items == null ? 0 : _items.Length;
            int required = checked(_count + minimumFree);
            int newLength = Math.Max(required, length == 0 ? 8 : (int)Math.Min((long)length * 2, Array.MaxLength));
            T[] items = new T[newLength];
            if (_count != 0)
            {
                Array.Copy(_items, items, _count);
            }

            _items = items;
        }
    }
}

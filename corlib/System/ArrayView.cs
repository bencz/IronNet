using System.Collections.Generic;

namespace System
{
    // A range of an array, standing in for the spans that the imported .NET collection and LINQ code uses over arrays
    // and the backing arrays of List<T> (the VM has no Span<T> yet). Like a span it reads and writes the array in place
    // and checks each index against its own length.
    internal readonly struct ArrayView<T>
    {
        private readonly T[] _array;
        private readonly int _start;
        private readonly int _length;

        public ArrayView(T[] array)
        {
            _array = array;
            _start = 0;
            _length = array.Length;
        }

        public ArrayView(T[] array, int start, int length)
        {
            if ((uint)start > (uint)array.Length || (uint)length > (uint)(array.Length - start))
            {
                throw new ArgumentOutOfRangeException();
            }

            _array = array;
            _start = start;
            _length = length;
        }

        // The used part of a list's backing array, as CollectionsMarshal.AsSpan returns it.
        public ArrayView(List<T> list)
        {
            _array = list._items;
            _start = 0;
            _length = list._size;
        }

        public static implicit operator ArrayView<T>(T[] array) => new ArrayView<T>(array);

        public int Length => _length;

        public bool IsEmpty => _length == 0;

        public T this[int index]
        {
            get
            {
                if ((uint)index >= (uint)_length)
                {
                    throw new IndexOutOfRangeException();
                }

                return _array[_start + index];
            }
            set
            {
                if ((uint)index >= (uint)_length)
                {
                    throw new IndexOutOfRangeException();
                }

                _array[_start + index] = value;
            }
        }

        public ArrayView<T> Slice(int start) => Slice(start, _length - start);

        public ArrayView<T> Slice(int start, int length)
        {
            if ((uint)start > (uint)_length || (uint)length > (uint)(_length - start))
            {
                throw new ArgumentOutOfRangeException();
            }

            return new ArrayView<T>(_array, _start + start, length);
        }

        public void CopyTo(ArrayView<T> destination)
        {
            if (_length > destination._length)
            {
                throw new ArgumentException(SR.Argument_DestinationTooShort, nameof(destination));
            }

            Array.Copy(_array, _start, destination._array, destination._start, _length);
        }

        public void Fill(T value)
        {
            for (int i = 0; i < _length; i++)
            {
                _array[_start + i] = value;
            }
        }

        // MemoryExtensions.Sort: the same introsort as Array.Sort.
        public void Sort() => Sort(Comparer<T>.Default.Compare);

        public void Sort(Comparison<T> comparison) => ArraySortHelper<T, object>.Sort(_array, null, _start, _length, comparison);

        public int IndexOf(T value)
        {
            for (int i = 0; i < _length; i++)
            {
                if (EqualityComparer<T>.Default.Equals(_array[_start + i], value))
                {
                    return i;
                }
            }

            return -1;
        }

        public bool Contains(T value, IEqualityComparer<T> comparer)
        {
            comparer ??= EqualityComparer<T>.Default;
            for (int i = 0; i < _length; i++)
            {
                if (comparer.Equals(_array[_start + i], value))
                {
                    return true;
                }
            }

            return false;
        }

        public bool SequenceEqual(ArrayView<T> other, IEqualityComparer<T> comparer)
        {
            if (_length != other._length)
            {
                return false;
            }

            comparer ??= EqualityComparer<T>.Default;
            for (int i = 0; i < _length; i++)
            {
                if (!comparer.Equals(_array[_start + i], other._array[other._start + i]))
                {
                    return false;
                }
            }

            return true;
        }

        public T[] ToArray()
        {
            if (_length == 0)
            {
                return Array.Empty<T>();
            }

            T[] result = new T[_length];
            Array.Copy(_array, _start, result, 0, _length);
            return result;
        }

        public Enumerator GetEnumerator() => new Enumerator(this);

        public struct Enumerator
        {
            private readonly ArrayView<T> _view;
            private int _index;

            internal Enumerator(ArrayView<T> view)
            {
                _view = view;
                _index = -1;
            }

            public bool MoveNext()
            {
                int index = _index + 1;
                if (index < _view._length)
                {
                    _index = index;
                    return true;
                }

                return false;
            }

            public T Current => _view._array[_view._start + _index];
        }
    }
}

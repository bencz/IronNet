// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Linq/src/System/Linq/Where.SpeedOpt.cs

using System.Collections.Generic;

namespace System.Linq
{
    public static partial class Enumerable
    {
        private sealed partial class IEnumerableWhereIterator<TSource>
        {
            public override int GetCount(bool onlyIfCheap)
            {
                if (onlyIfCheap)
                {
                    return -1;
                }

                int count = 0;

                foreach (TSource item in _source)
                {
                    if (_predicate(item))
                    {
                        checked
                        {
                            count++;
                        }
                    }
                }

                return count;
            }

            public override TSource[] ToArray()
            {
                SegmentedArrayBuilder<TSource> builder = default;

                Func<TSource, bool> predicate = _predicate;
                foreach (TSource item in _source)
                {
                    if (predicate(item))
                    {
                        builder.Add(item);
                    }
                }

                TSource[] result = builder.ToArray();
                builder.Dispose();

                return result;
            }

            public override List<TSource> ToList()
            {
                SegmentedArrayBuilder<TSource> builder = default;

                Func<TSource, bool> predicate = _predicate;
                foreach (TSource item in _source)
                {
                    if (predicate(item))
                    {
                        builder.Add(item);
                    }
                }

                List<TSource> result = builder.ToList();
                builder.Dispose();

                return result;
            }

            public override TSource TryGetFirst(out bool found)
            {
                Func<TSource, bool> predicate = _predicate;

                foreach (TSource item in _source)
                {
                    if (predicate(item))
                    {
                        found = true;
                        return item;
                    }
                }

                found = false;
                return default;
            }

            public override TSource TryGetLast(out bool found)
            {
                using IEnumerator<TSource> e = _source.GetEnumerator();

                if (e.MoveNext())
                {
                    Func<TSource, bool> predicate = _predicate;
                    TSource last = default;
                    do
                    {
                        TSource current = e.Current;
                        if (predicate(current))
                        {
                            last = current;
                            found = true;

                            while (e.MoveNext())
                            {
                                current = e.Current;
                                if (predicate(current))
                                {
                                    last = current;
                                }
                            }

                            return last;
                        }
                    }
                    while (e.MoveNext());
                }

                found = false;
                return default;
            }

            public override TSource TryGetElementAt(int index, out bool found)
            {
                if (index >= 0)
                {
                    Func<TSource, bool> predicate = _predicate;

                    foreach (TSource item in _source)
                    {
                        if (predicate(item))
                        {
                            if (index == 0)
                            {
                                found = true;
                                return item;
                            }

                            index--;
                        }
                    }
                }

                found = false;
                return default;
            }

            public override bool Contains(TSource value)
            {
                Func<TSource, bool> predicate = _predicate;

                foreach (TSource item in _source)
                {
                    if (predicate(item) && EqualityComparer<TSource>.Default.Equals(item, value))
                    {
                        return true;
                    }
                }

                return false;
            }
        }

        private sealed partial class ArrayWhereIterator<TSource>
        {
            public override int GetCount(bool onlyIfCheap) => GetCount(onlyIfCheap, _source, _predicate);

            public static int GetCount(bool onlyIfCheap, ArrayView<TSource> source, Func<TSource, bool> predicate)
            {
                // In case someone uses Count() to force evaluation of
                // the selector, run it provided `onlyIfCheap` is false.

                if (onlyIfCheap)
                {
                    return -1;
                }

                int count = 0;

                foreach (TSource item in source)
                {
                    if (predicate(item))
                    {
                        checked { count++; }
                    }
                }

                return count;
            }

            public override TSource[] ToArray() => ToArray(_source, _predicate);

            public static TSource[] ToArray(ArrayView<TSource> source, Func<TSource, bool> predicate)
            {
                SegmentedArrayBuilder<TSource> builder = default;

                foreach (TSource item in source)
                {
                    if (predicate(item))
                    {
                        builder.Add(item);
                    }
                }

                TSource[] result = builder.ToArray();
                builder.Dispose();

                return result;
            }

            public override List<TSource> ToList() => ToList(_source, _predicate);

            public static List<TSource> ToList(ArrayView<TSource> source, Func<TSource, bool> predicate)
            {
                SegmentedArrayBuilder<TSource> builder = default;

                foreach (TSource item in source)
                {
                    if (predicate(item))
                    {
                        builder.Add(item);
                    }
                }

                List<TSource> result = builder.ToList();
                builder.Dispose();

                return result;
            }

            public override TSource TryGetFirst(out bool found)
            {
                Func<TSource, bool> predicate = _predicate;

                foreach (TSource item in _source)
                {
                    if (predicate(item))
                    {
                        found = true;
                        return item;
                    }
                }

                found = false;
                return default;
            }

            public override TSource TryGetLast(out bool found)
            {
                TSource[] source = _source;
                Func<TSource, bool> predicate = _predicate;

                for (int i = source.Length - 1; i >= 0; i--)
                {
                    if (predicate(source[i]))
                    {
                        found = true;
                        return source[i];
                    }
                }

                found = false;
                return default;
            }

            public override TSource TryGetElementAt(int index, out bool found)
            {
                if (index >= 0)
                {
                    Func<TSource, bool> predicate = _predicate;

                    foreach (TSource item in _source)
                    {
                        if (predicate(item))
                        {
                            if (index == 0)
                            {
                                found = true;
                                return item;
                            }

                            index--;
                        }
                    }
                }

                found = false;
                return default;
            }

            public override bool Contains(TSource value)
            {
                Func<TSource, bool> predicate = _predicate;

                foreach (TSource item in _source)
                {
                    if (predicate(item) && EqualityComparer<TSource>.Default.Equals(item, value))
                    {
                        return true;
                    }
                }

                return false;
            }
        }

        private sealed partial class ListWhereIterator<TSource> : Iterator<TSource>
        {
            public override int GetCount(bool onlyIfCheap) => ArrayWhereIterator<TSource>.GetCount(onlyIfCheap, new ArrayView<TSource>(_source), _predicate);

            public override TSource[] ToArray() => ArrayWhereIterator<TSource>.ToArray(new ArrayView<TSource>(_source), _predicate);

            public override List<TSource> ToList() => ArrayWhereIterator<TSource>.ToList(new ArrayView<TSource>(_source), _predicate);

            public override TSource TryGetFirst(out bool found)
            {
                Func<TSource, bool> predicate = _predicate;

                foreach (TSource item in new ArrayView<TSource>(_source))
                {
                    if (predicate(item))
                    {
                        found = true;
                        return item;
                    }
                }

                found = false;
                return default;
            }

            public override TSource TryGetLast(out bool found)
            {
                ArrayView<TSource> source = new ArrayView<TSource>(_source);
                Func<TSource, bool> predicate = _predicate;

                for (int i = source.Length - 1; i >= 0; i--)
                {
                    if (predicate(source[i]))
                    {
                        found = true;
                        return source[i];
                    }
                }

                found = false;
                return default;
            }

            public override TSource TryGetElementAt(int index, out bool found)
            {
                if (index >= 0)
                {
                    Func<TSource, bool> predicate = _predicate;

                    foreach (TSource item in new ArrayView<TSource>(_source))
                    {
                        if (predicate(item))
                        {
                            if (index == 0)
                            {
                                found = true;
                                return item;
                            }

                            index--;
                        }
                    }
                }

                found = false;
                return default;
            }

            public override bool Contains(TSource value)
            {
                Func<TSource, bool> predicate = _predicate;

                foreach (TSource item in _source)
                {
                    if (predicate(item) && EqualityComparer<TSource>.Default.Equals(item, value))
                    {
                        return true;
                    }
                }

                return false;
            }
        }

        private sealed partial class ArrayWhereSelectIterator<TSource, TResult>
        {
            public override int GetCount(bool onlyIfCheap) => GetCount(onlyIfCheap, _source, _predicate, _selector);

            public static int GetCount(bool onlyIfCheap, ArrayView<TSource> source, Func<TSource, bool> predicate, Func<TSource, TResult> selector)
            {
                // In case someone uses Count() to force evaluation of
                // the selector, run it provided `onlyIfCheap` is false.

                if (onlyIfCheap)
                {
                    return -1;
                }

                int count = 0;

                foreach (TSource item in source)
                {
                    if (predicate(item))
                    {
                        selector(item);
                        checked
                        {
                            count++;
                        }
                    }
                }

                return count;
            }

            public override TResult[] ToArray() => ToArray(_source, _predicate, _selector);

            public static TResult[] ToArray(ArrayView<TSource> source, Func<TSource, bool> predicate, Func<TSource, TResult> selector)
            {
                SegmentedArrayBuilder<TResult> builder = default;

                foreach (TSource item in source)
                {
                    if (predicate(item))
                    {
                        builder.Add(selector(item));
                    }
                }

                TResult[] result = builder.ToArray();
                builder.Dispose();

                return result;
            }

            public override List<TResult> ToList() => ToList(_source, _predicate, _selector);

            public static List<TResult> ToList(ArrayView<TSource> source, Func<TSource, bool> predicate, Func<TSource, TResult> selector)
            {
                SegmentedArrayBuilder<TResult> builder = default;

                foreach (TSource item in source)
                {
                    if (predicate(item))
                    {
                        builder.Add(selector(item));
                    }
                }

                List<TResult> result = builder.ToList();
                builder.Dispose();

                return result;
            }

            public override TResult TryGetFirst(out bool found) => TryGetFirst(_source, _predicate, _selector, out found);

            public static TResult TryGetFirst(ArrayView<TSource> source, Func<TSource, bool> predicate, Func<TSource, TResult> selector, out bool found)
            {
                foreach (TSource item in source)
                {
                    if (predicate(item))
                    {
                        found = true;
                        return selector(item);
                    }
                }

                found = false;
                return default;
            }

            public override TResult TryGetLast(out bool found) => TryGetLast(_source, _predicate, _selector, out found);

            public static TResult TryGetLast(ArrayView<TSource> source, Func<TSource, bool> predicate, Func<TSource, TResult> selector, out bool found)
            {
                for (int i = source.Length - 1; i >= 0; i--)
                {
                    if (predicate(source[i]))
                    {
                        found = true;
                        return selector(source[i]);
                    }
                }

                found = false;
                return default;
            }

            public override TResult TryGetElementAt(int index, out bool found) => TryGetElementAt(_source, _predicate, _selector, index, out found);

            public static TResult TryGetElementAt(ArrayView<TSource> source, Func<TSource, bool> predicate, Func<TSource, TResult> selector, int index, out bool found)
            {
                if (index >= 0)
                {
                    foreach (TSource item in source)
                    {
                        if (predicate(item))
                        {
                            if (index == 0)
                            {
                                found = true;
                                return selector(item);
                            }

                            index--;
                        }
                    }
                }

                found = false;
                return default;
            }

            public override bool Contains(TResult value) => Contains(_source, _predicate, _selector, value);

            public static bool Contains(ArrayView<TSource> source, Func<TSource, bool> predicate, Func<TSource, TResult> selector, TResult value)
            {
                foreach (TSource item in source)
                {
                    if (predicate(item) && EqualityComparer<TResult>.Default.Equals(selector(item), value))
                    {
                        return true;
                    }
                }

                return false;
            }
        }

        private sealed partial class ListWhereSelectIterator<TSource, TResult>
        {
            public override int GetCount(bool onlyIfCheap) => ArrayWhereSelectIterator<TSource, TResult>.GetCount(onlyIfCheap, new ArrayView<TSource>(_source), _predicate, _selector);

            public override TResult[] ToArray() => ArrayWhereSelectIterator<TSource, TResult>.ToArray(new ArrayView<TSource>(_source), _predicate, _selector);

            public override List<TResult> ToList() => ArrayWhereSelectIterator<TSource, TResult>.ToList(new ArrayView<TSource>(_source), _predicate, _selector);

            public override TResult TryGetElementAt(int index, out bool found) => ArrayWhereSelectIterator<TSource, TResult>.TryGetElementAt(new ArrayView<TSource>(_source), _predicate, _selector, index, out found);

            public override TResult TryGetFirst(out bool found) => ArrayWhereSelectIterator<TSource, TResult>.TryGetFirst(new ArrayView<TSource>(_source), _predicate, _selector, out found);

            public override TResult TryGetLast(out bool found) => ArrayWhereSelectIterator<TSource, TResult>.TryGetLast(new ArrayView<TSource>(_source), _predicate, _selector, out found);

            public override bool Contains(TResult value) => ArrayWhereSelectIterator<TSource, TResult>.Contains(new ArrayView<TSource>(_source), _predicate, _selector, value);
        }

        private sealed partial class IEnumerableWhereSelectIterator<TSource, TResult>
        {
            public override int GetCount(bool onlyIfCheap)
            {
                // In case someone uses Count() to force evaluation of
                // the selector, run it provided `onlyIfCheap` is false.

                if (onlyIfCheap)
                {
                    return -1;
                }

                int count = 0;

                foreach (TSource item in _source)
                {
                    if (_predicate(item))
                    {
                        _selector(item);
                        checked
                        {
                            count++;
                        }
                    }
                }

                return count;
            }

            public override TResult[] ToArray()
            {
                SegmentedArrayBuilder<TResult> builder = default;

                Func<TSource, bool> predicate = _predicate;
                Func<TSource, TResult> selector = _selector;
                foreach (TSource item in _source)
                {
                    if (predicate(item))
                    {
                        builder.Add(selector(item));
                    }
                }

                TResult[] result = builder.ToArray();
                builder.Dispose();

                return result;
            }

            public override List<TResult> ToList()
            {
                SegmentedArrayBuilder<TResult> builder = default;

                Func<TSource, bool> predicate = _predicate;
                Func<TSource, TResult> selector = _selector;
                foreach (TSource item in _source)
                {
                    if (predicate(item))
                    {
                        builder.Add(selector(item));
                    }
                }

                List<TResult> result = builder.ToList();
                builder.Dispose();

                return result;
            }

            public override TResult TryGetFirst(out bool found)
            {
                Func<TSource, bool> predicate = _predicate;

                foreach (TSource item in _source)
                {
                    if (predicate(item))
                    {
                        found = true;
                        return _selector(item);
                    }
                }

                found = false;
                return default;
            }

            public override TResult TryGetLast(out bool found)
            {
                using IEnumerator<TSource> e = _source.GetEnumerator();

                if (e.MoveNext())
                {
                    Func<TSource, bool> predicate = _predicate;
                    TSource last = default;
                    do
                    {
                        TSource current = e.Current;
                        if (predicate(current))
                        {
                            last = current;
                            found = true;

                            while (e.MoveNext())
                            {
                                current = e.Current;
                                if (predicate(current))
                                {
                                    last = current;
                                }
                            }

                            return _selector(last);
                        }
                    }
                    while (e.MoveNext());
                }

                found = false;
                return default;
            }

            public override TResult TryGetElementAt(int index, out bool found)
            {
                if (index >= 0)
                {
                    Func<TSource, bool> predicate = _predicate;

                    foreach (TSource item in _source)
                    {
                        if (predicate(item))
                        {
                            if (index == 0)
                            {
                                found = true;
                                return _selector(item);
                            }

                            index--;
                        }
                    }
                }

                found = false;
                return default;
            }

            public override bool Contains(TResult value)
            {
                Func<TSource, bool> predicate = _predicate;

                foreach (TSource item in _source)
                {
                    if (predicate(item) && EqualityComparer<TResult>.Default.Equals(_selector(item), value))
                    {
                        return true;
                    }
                }

                return false;
            }
        }
    }
}

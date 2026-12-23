using System.Collections;
using System.Collections.Generic;
using System.Runtime.CompilerServices;

namespace System
{
    /// <summary>
    /// Provides methods for creating, manipulating, searching, and sorting arrays
    /// </summary>
    public abstract partial class Array : ICloneable, Collections.IList, Collections.IStructuralComparable, Collections.IStructuralEquatable
    {
        // The largest element count the growth policies of the collections request (.NET's Array.MaxLength).
        internal const int MaxLength = 0x7FFFFFC7;

        int Collections.ICollection.Count => Length;

        public bool IsReadOnly => false;
        public bool IsFixedSize => true;
        public bool IsSynchronized => false;
        public object SyncRoot => this;

        object Collections.IList.this[int index]
        {
            get => GetValue(index);
            set => SetValue(value, index);
        }

        int Collections.IList.Add(object value)
        {
            throw new NotSupportedException("Collection was of a fixed size.");
        }

        void Collections.IList.Clear()
        {
            Clear(this, GetLowerBound(0), Length);
        }

        bool Collections.IList.Contains(object value)
        {
            return IndexOf(this, value) >= GetLowerBound(0);
        }

        int Collections.IList.IndexOf(object value)
        {
            return IndexOf(this, value);
        }

        void Collections.IList.Insert(int index, object value)
        {
            throw new NotSupportedException("Collection was of a fixed size.");
        }

        void Collections.IList.Remove(object value)
        {
            throw new NotSupportedException("Collection was of a fixed size.");
        }

        void Collections.IList.RemoveAt(int index)
        {
            throw new NotSupportedException("Collection was of a fixed size.");
        }

        public object Clone()
        {
            return MemberwiseClone();
        }

        public void CopyTo(Array array, int index)
        {
            if (array != null && array.Rank != 1)
            {
                throw new ArgumentException("The destination array must be one-dimensional.");
            }

            Copy(this, GetLowerBound(0), array, index, Length);
        }

        public void CopyTo(Array array, long index)
        {
            if (index < int.MinValue || index > int.MaxValue)
            {
                throw new ArgumentOutOfRangeException("index");
            }

            CopyTo(array, (int)index);
        }

        /// <summary>
        /// Gets the total number of elements in all the dimensions of the Array
        /// </summary>
        public extern int Length
        {
            [MethodImpl(MethodImplOptions.InternalCall)]
            get;
        }

        /// <summary>
        /// Gets a 64-bit integer that represents the total number of elements
        /// </summary>
        public long LongLength => Length;

        public static T[] Empty<T>()
        {
            return EmptyArray<T>.Value;
        }

        public static int IndexOf<T>(T[] array, T value)
        {
            ArgumentNullException.ThrowIfNull(array);
            return IndexOf(array, value, 0, array.Length);
        }

        public static int IndexOf<T>(T[] array, T value, int startIndex)
        {
            ArgumentNullException.ThrowIfNull(array);
            return IndexOf(array, value, startIndex, array.Length - startIndex);
        }

        public static int IndexOf<T>(T[] array, T value, int startIndex, int count)
        {
            ArgumentNullException.ThrowIfNull(array);

            if ((uint)startIndex > (uint)array.Length)
            {
                throw new ArgumentOutOfRangeException(nameof(startIndex), SR.ArgumentOutOfRange_IndexMustBeLessOrEqual);
            }

            if ((uint)count > (uint)(array.Length - startIndex))
            {
                throw new ArgumentOutOfRangeException(nameof(count), SR.ArgumentOutOfRange_Count);
            }

            EqualityComparer<T> comparer = EqualityComparer<T>.Default;
            int endIndex = startIndex + count;
            for (int i = startIndex; i < endIndex; i++)
            {
                if (comparer.Equals(array[i], value))
                {
                    return i;
                }
            }
            return -1;
        }

        public static int LastIndexOf<T>(T[] array, T value)
        {
            ArgumentNullException.ThrowIfNull(array);
            return LastIndexOf(array, value, array.Length - 1, array.Length);
        }

        public static int LastIndexOf<T>(T[] array, T value, int startIndex)
        {
            ArgumentNullException.ThrowIfNull(array);
            return LastIndexOf(array, value, startIndex, (array.Length == 0) ? 0 : (startIndex + 1));
        }

        public static int LastIndexOf<T>(T[] array, T value, int startIndex, int count)
        {
            ArgumentNullException.ThrowIfNull(array);

            if (array.Length == 0)
            {
                // An empty array accepts startIndex -1 and 0 with count 0, for compatibility.
                if (startIndex != -1 && startIndex != 0)
                {
                    throw new ArgumentOutOfRangeException(nameof(startIndex), SR.ArgumentOutOfRange_IndexMustBeLess);
                }

                if (count != 0)
                {
                    throw new ArgumentOutOfRangeException(nameof(count), SR.ArgumentOutOfRange_Count);
                }
                return -1;
            }

            if ((uint)startIndex >= (uint)array.Length)
            {
                throw new ArgumentOutOfRangeException(nameof(startIndex), SR.ArgumentOutOfRange_IndexMustBeLess);
            }

            if (count < 0 || startIndex - count + 1 < 0)
            {
                throw new ArgumentOutOfRangeException(nameof(count), SR.ArgumentOutOfRange_Count);
            }

            EqualityComparer<T> comparer = EqualityComparer<T>.Default;
            int endIndex = startIndex - count + 1;
            for (int i = startIndex; i >= endIndex; i--)
            {
                if (comparer.Equals(array[i], value))
                {
                    return i;
                }
            }
            return -1;
        }

        public static void Resize<T>(ref T[] array, int newSize)
        {
            if (newSize < 0)
            {
                throw new ArgumentOutOfRangeException(nameof(newSize), SR.ArgumentOutOfRange_NeedNonNegNum);
            }

            T[] larray = array;
            if (larray == null)
            {
                array = new T[newSize];
                return;
            }

            if (larray.Length != newSize)
            {
                T[] newArray = new T[newSize];
                Copy(larray, 0, newArray, 0, Math.Min(newSize, larray.Length));
                array = newArray;
            }
        }

        private static void CheckRange(int arrayLength, int index, int length)
        {
            if (index < 0)
            {
                throw new ArgumentOutOfRangeException(nameof(index), SR.ArgumentOutOfRange_NeedNonNegNum);
            }
            if (length < 0)
            {
                throw new ArgumentOutOfRangeException(nameof(length), SR.ArgumentOutOfRange_NeedNonNegNum);
            }
            if (arrayLength - index < length)
            {
                throw new ArgumentException(SR.Argument_InvalidOffLen);
            }
        }

        public static void Sort<T>(T[] array)
        {
            ArgumentNullException.ThrowIfNull(array);
            Sort(array, 0, array.Length, null);
        }

        public static void Sort<T>(T[] array, IComparer<T> comparer)
        {
            ArgumentNullException.ThrowIfNull(array);
            Sort(array, 0, array.Length, comparer);
        }

        public static void Sort<T>(T[] array, int index, int length)
        {
            Sort(array, index, length, null);
        }

        public static void Sort<T>(T[] array, int index, int length, IComparer<T> comparer)
        {
            ArgumentNullException.ThrowIfNull(array);
            CheckRange(array.Length, index, length);

            if (length > 1)
            {
                ArraySortHelper<T, object>.Sort(array, null, index, length, (comparer ?? Comparer<T>.Default).Compare);
            }
        }

        public static void Sort<T>(T[] array, Comparison<T> comparison)
        {
            ArgumentNullException.ThrowIfNull(array);
            ArgumentNullException.ThrowIfNull(comparison);
            ArraySortHelper<T, object>.Sort(array, null, 0, array.Length, comparison);
        }

        public static void Sort<TKey, TValue>(TKey[] keys, TValue[] items)
        {
            ArgumentNullException.ThrowIfNull(keys);
            Sort(keys, items, 0, keys.Length, null);
        }

        public static void Sort<TKey, TValue>(TKey[] keys, TValue[] items, IComparer<TKey> comparer)
        {
            ArgumentNullException.ThrowIfNull(keys);
            Sort(keys, items, 0, keys.Length, comparer);
        }

        public static void Sort<TKey, TValue>(TKey[] keys, TValue[] items, int index, int length)
        {
            Sort(keys, items, index, length, null);
        }

        public static void Sort<TKey, TValue>(TKey[] keys, TValue[] items, int index, int length, IComparer<TKey> comparer)
        {
            ArgumentNullException.ThrowIfNull(keys);
            if (index < 0)
            {
                throw new ArgumentOutOfRangeException(nameof(index), SR.ArgumentOutOfRange_NeedNonNegNum);
            }
            if (length < 0)
            {
                throw new ArgumentOutOfRangeException(nameof(length), SR.ArgumentOutOfRange_NeedNonNegNum);
            }
            if (keys.Length - index < length || (items != null && index > items.Length - length))
            {
                throw new ArgumentException(SR.Argument_InvalidOffLen);
            }

            if (length > 1)
            {
                ArraySortHelper<TKey, TValue>.Sort(keys, items, index, length, (comparer ?? Comparer<TKey>.Default).Compare);
            }
        }

        public static void Sort(Array array)
        {
            ArgumentNullException.ThrowIfNull(array);
            Sort(array, null, array.GetLowerBound(0), array.Length, null);
        }

        public static void Sort(Array keys, Array items)
        {
            ArgumentNullException.ThrowIfNull(keys);
            Sort(keys, items, keys.GetLowerBound(0), keys.Length, null);
        }

        public static void Sort(Array array, int index, int length)
        {
            Sort(array, null, index, length, null);
        }

        public static void Sort(Array keys, Array items, int index, int length)
        {
            Sort(keys, items, index, length, null);
        }

        public static void Sort(Array array, IComparer comparer)
        {
            ArgumentNullException.ThrowIfNull(array);
            Sort(array, null, array.GetLowerBound(0), array.Length, comparer);
        }

        public static void Sort(Array keys, Array items, IComparer comparer)
        {
            ArgumentNullException.ThrowIfNull(keys);
            Sort(keys, items, keys.GetLowerBound(0), keys.Length, comparer);
        }

        public static void Sort(Array array, int index, int length, IComparer comparer)
        {
            Sort(array, null, index, length, comparer);
        }

        // The elements are sorted as objects (boxed) with the same algorithm as the generic overloads, so the
        // resulting order is the one .NET produces.
        public static void Sort(Array keys, Array items, int index, int length, IComparer comparer)
        {
            ArgumentNullException.ThrowIfNull(keys);
            if (keys.Rank != 1 || (items != null && items.Rank != 1))
            {
                throw new RankException(SR.Rank_MultiDimNotSupported);
            }

            int keysLowerBound = keys.GetLowerBound(0);
            if (items != null && keysLowerBound != items.GetLowerBound(0))
            {
                throw new ArgumentException(SR.Arg_LowerBoundsMustMatch);
            }

            if (index < keysLowerBound)
            {
                throw new ArgumentOutOfRangeException(nameof(index), SR.ArgumentOutOfRange_NeedNonNegNum);
            }
            if (length < 0)
            {
                throw new ArgumentOutOfRangeException(nameof(length), SR.ArgumentOutOfRange_NeedNonNegNum);
            }
            if (keys.Length - (index - keysLowerBound) < length || (items != null && (index - keysLowerBound) > items.Length - length))
            {
                throw new ArgumentException(SR.Argument_InvalidOffLen);
            }

            if (length <= 1)
            {
                return;
            }

            object[] boxedKeys = new object[length];
            object[] boxedItems = items == null ? null : new object[length];
            for (int i = 0; i < length; i++)
            {
                boxedKeys[i] = keys.GetValue(index + i);
                if (items != null)
                {
                    boxedItems[i] = items.GetValue(index + i);
                }
            }

            IComparer objectComparer = comparer ?? Comparer.Default;
            ArraySortHelper<object, object>.Sort(boxedKeys, boxedItems, 0, length, objectComparer.Compare);

            for (int i = 0; i < length; i++)
            {
                keys.SetValue(boxedKeys[i], index + i);
                if (items != null)
                {
                    items.SetValue(boxedItems[i], index + i);
                }
            }
        }

        public static int BinarySearch<T>(T[] array, T value)
        {
            ArgumentNullException.ThrowIfNull(array);
            return BinarySearch(array, 0, array.Length, value, null);
        }

        public static int BinarySearch<T>(T[] array, T value, IComparer<T> comparer)
        {
            ArgumentNullException.ThrowIfNull(array);
            return BinarySearch(array, 0, array.Length, value, comparer);
        }

        public static int BinarySearch<T>(T[] array, int index, int length, T value)
        {
            return BinarySearch(array, index, length, value, null);
        }

        public static int BinarySearch<T>(T[] array, int index, int length, T value, IComparer<T> comparer)
        {
            ArgumentNullException.ThrowIfNull(array);
            CheckRange(array.Length, index, length);
            return ArraySortHelper<T, object>.BinarySearch(array, index, length, value, comparer);
        }

        public static Collections.ObjectModel.ReadOnlyCollection<T> AsReadOnly<T>(T[] array)
        {
            if (array == null)
            {
                throw new ArgumentNullException("array");
            }

            return new Collections.ObjectModel.ReadOnlyCollection<T>(array);
        }

        /// <summary>
        /// Gets the rank (number of dimensions) of the Array
        /// </summary>
        public extern int Rank
        {
            [MethodImpl(MethodImplOptions.InternalCall)]
            get;
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern int GetLength(int dimension);

        public long GetLongLength(int dimension)
        {
            return GetLength(dimension);
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern int GetLowerBound(int dimension);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern int GetUpperBound(int dimension);

        /// <summary>
        /// Gets the value at the specified position in the Array
        /// </summary>
        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern object GetValue(int index);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern object GetValue(int index1, int index2);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern object GetValue(int index1, int index2, int index3);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern object GetValue(params int[] indices);

        // Stores with .NET's conversions (src/corlib/array.c): primitive widening, an enum's value into its underlying
        // primitive, null as the default value of a value type.
        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern void SetValue(object value, int index);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern void SetValue(object value, int index1, int index2);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern void SetValue(object value, int index1, int index2, int index3);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern void SetValue(object value, params int[] indices);

        public static Array CreateInstance(Type elementType, int length)
        {
            return CreateInstance(elementType, new int[] { length });
        }

        public static Array CreateInstance(Type elementType, int length1, int length2)
        {
            return CreateInstance(elementType, new int[] { length1, length2 });
        }

        public static Array CreateInstance(Type elementType, int length1, int length2, int length3)
        {
            return CreateInstance(elementType, new int[] { length1, length2, length3 });
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern Array CreateInstance(Type elementType, int[] lengths);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern Array CreateInstance(Type elementType, int[] lengths, int[] lowerBounds);

        /// <summary>
        /// Copies a range of elements from an Array starting at the first element
        /// </summary>
        public static void Copy(Array sourceArray, Array destinationArray, int length)
        {
            ArgumentNullException.ThrowIfNull(sourceArray);
            ArgumentNullException.ThrowIfNull(destinationArray);
            Copy(sourceArray, sourceArray.GetLowerBound(0), destinationArray, destinationArray.GetLowerBound(0), length);
        }

        /// <summary>
        /// Copies a range of elements from an Array starting at the specified source index
        /// </summary>
        // The checks of .NET's Array.CopyImpl, in its order; the native copy converts the elements (ECMA-335 widening,
        // boxing, unboxing, checked reference stores).
        public static void Copy(Array sourceArray, int sourceIndex, Array destinationArray, int destinationIndex, int length)
        {
            ArgumentNullException.ThrowIfNull(sourceArray);
            ArgumentNullException.ThrowIfNull(destinationArray);

            if (sourceArray.GetType() != destinationArray.GetType() && sourceArray.Rank != destinationArray.Rank)
            {
                throw new RankException(SR.Rank_MustMatch);
            }

            ArgumentOutOfRangeException.ThrowIfNegative(length);

            int srcLB = sourceArray.GetLowerBound(0);
            ArgumentOutOfRangeException.ThrowIfLessThan(sourceIndex, srcLB);
            if ((sourceIndex - srcLB < 0) || ((uint)(sourceIndex - srcLB + length) > (uint)sourceArray.Length))
            {
                throw new ArgumentException(SR.Arg_LongerThanSrcArray, nameof(sourceArray));
            }

            int dstLB = destinationArray.GetLowerBound(0);
            ArgumentOutOfRangeException.ThrowIfLessThan(destinationIndex, dstLB);
            if ((destinationIndex - dstLB < 0) || ((uint)(destinationIndex - dstLB + length) > (uint)destinationArray.Length))
            {
                throw new ArgumentException(SR.Arg_LongerThanDestArray, nameof(destinationArray));
            }

            Type sourceElement = sourceArray.GetType().GetElementType();
            Type destinationElement = destinationArray.GetType().GetElementType();
            switch (GetCopyKind(sourceElement, destinationElement))
            {
                case CopyKind.Simple:
                case CopyKind.MustCast:
                    CopyCore(sourceArray, sourceIndex, destinationArray, destinationIndex, length);
                    break;
                case CopyKind.Box:
                case CopyKind.Widen:
                    for (int i = 0; i < length; i++)
                    {
                        destinationArray.SetValue(sourceArray.GetValue(sourceIndex + i), destinationIndex + i);
                    }
                    break;
                case CopyKind.Unbox:
                    for (int i = 0; i < length; i++)
                    {
                        object value = sourceArray.GetValue(sourceIndex + i);
                        if (value == null || !IsUnboxableTo(value.GetType(), destinationElement))
                        {
                            throw new InvalidCastException(SR.InvalidCast_DownCastArrayElement);
                        }
                        destinationArray.SetValue(value, destinationIndex + i);
                    }
                    break;
                default:
                    throw new ArrayTypeMismatchException(SR.ArrayTypeMismatch_CantAssignType);
            }
        }

        // How Array.Copy moves elements between two element types (.NET's ArrayAssignType).
        private enum CopyKind
        {
            Simple,
            MustCast,
            Box,
            Unbox,
            Widen,
            Mismatch,
        }

        private static CopyKind GetCopyKind(Type source, Type destination)
        {
            if (source == destination)
            {
                return CopyKind.Simple;
            }

            if (!source.IsValueType && !destination.IsValueType)
            {
                if (destination.IsAssignableFrom(source))
                {
                    return CopyKind.Simple;
                }
                if (source.IsAssignableFrom(destination) || source.IsInterface || destination.IsInterface)
                {
                    return CopyKind.MustCast;
                }
                return CopyKind.Mismatch;
            }

            if (source.IsValueType && destination.IsValueType)
            {
                Type sourcePrimitive = source.IsEnum ? source.GetEnumUnderlyingType() : source;
                Type destinationPrimitive = destination.IsEnum ? destination.GetEnumUnderlyingType() : destination;
                if (!sourcePrimitive.IsPrimitive || !destinationPrimitive.IsPrimitive)
                {
                    return CopyKind.Mismatch;
                }
                if (sourcePrimitive == destinationPrimitive || IsSameSizeInteger(sourcePrimitive, destinationPrimitive))
                {
                    return CopyKind.Simple;
                }
                if (!source.IsEnum && !destination.IsEnum && CanPrimitiveWiden(sourcePrimitive, destinationPrimitive))
                {
                    return CopyKind.Widen;
                }
                return CopyKind.Mismatch;
            }

            if (source.IsValueType)
            {
                return destination.IsAssignableFrom(source) ? CopyKind.Box : CopyKind.Mismatch;
            }

            return source.IsAssignableFrom(destination) ? CopyKind.Unbox : CopyKind.Mismatch;
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void CopyCore(Array sourceArray, int sourceIndex, Array destinationArray, int destinationIndex, int length);

        /// <summary>
        /// Sets a range of elements in an array to the default value of each element type
        /// </summary>
        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern void Clear(Array array, int index, int length);

        /// <summary>
        /// Searches for the specified object and returns the index of its first occurrence
        /// </summary>
        public static int IndexOf(Array array, object value)
        {
            if (array == null)
            {
                throw new ArgumentNullException("array");
            }

            return IndexOf(array, value, array.GetLowerBound(0), array.Length);
        }

        public static int IndexOf(Array array, object value, int startIndex)
        {
            if (array == null)
            {
                throw new ArgumentNullException("array");
            }

            int count = unchecked(array.Length - startIndex + array.GetLowerBound(0));
            return IndexOf(array, value, startIndex, count);
        }

        public static int IndexOf(Array array, object value, int startIndex, int count)
        {
            if (array == null)
            {
                throw new ArgumentNullException("array");
            }
            if (array.Rank != 1)
            {
                throw new RankException("Only one-dimensional arrays are supported.");
            }

            int lowerBound = array.GetLowerBound(0);
            long offset = (long)startIndex - lowerBound;
            if (offset < 0 || offset > array.Length)
            {
                throw new ArgumentOutOfRangeException("startIndex");
            }
            if (count < 0 || count > array.Length - offset)
            {
                throw new ArgumentOutOfRangeException("count");
            }

            for (int position = 0; position < count; position++)
            {
                int index = (int)((long)startIndex + position);
                object element = array.GetValue(index);
                if (element == null ? value == null : element.Equals(value))
                {
                    return index;
                }
            }

            return unchecked(lowerBound - 1);
        }

        /// <summary>
        /// Reverses the sequence of the elements in the entire one-dimensional Array
        /// </summary>
        public static void Reverse(Array array)
        {
            if (array == null)
            {
                throw new ArgumentNullException("array");
            }

            Reverse(array, array.GetLowerBound(0), array.Length);
        }

        public static void Reverse(Array array, int index, int length)
        {
            if (array == null)
            {
                throw new ArgumentNullException("array");
            }

            long offset = (long)index - array.GetLowerBound(0);
            if (offset < 0)
            {
                throw new ArgumentOutOfRangeException("index");
            }
            if (length < 0)
            {
                throw new ArgumentOutOfRangeException("length");
            }
            if (offset > array.Length || length > array.Length - offset)
            {
                throw new ArgumentException("The range exceeds the array bounds.");
            }
            if (array.Rank != 1)
            {
                throw new RankException("Only one-dimensional arrays are supported.");
            }

            for (int position = 0; position < length / 2; position++)
            {
                int left = (int)((long)index + position);
                int right = (int)((long)index + length - position - 1);
                object value = array.GetValue(left);
                array.SetValue(array.GetValue(right), left);
                array.SetValue(value, right);
            }
        }

        // Ported from dotnet/runtime v10.0.0 src/libraries/System.Private.CoreLib/src/System/Array.cs (MIT).
        int Collections.IStructuralComparable.CompareTo(object other, Collections.IComparer comparer)
        {
            if (other == null)
            {
                return 1;
            }

            Array o = other as Array;

            if (o == null || this.Length != o.Length)
            {
                ThrowHelper.ThrowArgumentException(ExceptionResource.ArgumentException_OtherNotArrayOfCorrectLength, ExceptionArgument.other);
            }

            int i = 0;
            int c = 0;

            while (i < o.Length && c == 0)
            {
                object left = GetValue(i);
                object right = o.GetValue(i);

                c = comparer.Compare(left, right);
                i++;
            }

            return c;
        }

        bool Collections.IStructuralEquatable.Equals(object other, Collections.IEqualityComparer comparer)
        {
            if (other == null)
            {
                return false;
            }

            if (ReferenceEquals(this, other))
            {
                return true;
            }

            if (other is not Array o || o.Length != this.Length)
            {
                return false;
            }

            int i = 0;
            while (i < o.Length)
            {
                object left = GetValue(i);
                object right = o.GetValue(i);

                if (!comparer.Equals(left, right))
                {
                    return false;
                }
                i++;
            }

            return true;
        }

        int Collections.IStructuralEquatable.GetHashCode(Collections.IEqualityComparer comparer)
        {
            if (comparer == null)
            {
                ThrowHelper.ThrowArgumentNullException(ExceptionArgument.comparer);
            }

            HashCode hashCode = default;

            for (int i = (this.Length >= 8 ? this.Length - 8 : 0); i < this.Length; i++)
            {
                hashCode.Add(comparer.GetHashCode(GetValue(i)));
            }

            return hashCode.ToHashCode();
        }

        public Collections.IEnumerator GetEnumerator()
        {
            return new ArrayEnumerator(this);
        }

        // IEnumerable<T>.GetEnumerator of an SZ array (the runtime dispatches to it). T may be a base type of the element
        // type when the array is used covariantly, as a string[] seen as IEnumerable<object>.
        private IEnumerator<T> InternalGetEnumerator<T>()
        {
            int length = Length;
            return length == 0 ? SZGenericArrayEnumerator<T>.Empty : new SZGenericArrayEnumerator<T>((T[])(object)this, length);
        }

        private int InternalGetCount<T>()
        {
            return Length;
        }

        private bool InternalGetIsReadOnly<T>()
        {
            return true;
        }

        // The IList<T> members of an SZ array (.NET's SZArrayHelper). T may be a base type of the element type when the
        // array is used covariantly; a store then checks the element type and throws ArrayTypeMismatchException.
        private T InternalGetItem<T>(int index)
        {
            ValidateVectorIndex(index);
            return ((T[])(object)this)[index];
        }

        private void InternalSetItem<T>(int index, T value)
        {
            ValidateVectorIndex(index);
            ((T[])(object)this)[index] = value;
        }

        private bool InternalContains<T>(T item)
        {
            return IndexOf((T[])(object)this, item, 0, Length) >= 0;
        }

        private int InternalIndexOf<T>(T item)
        {
            return IndexOf((T[])(object)this, item, 0, Length);
        }

        private void InternalCopyTo<T>(T[] array, int arrayIndex)
        {
            Copy(this, 0, array, arrayIndex, Length);
        }

        private void InternalAdd<T>(T item)
        {
            ThrowHelper.ThrowNotSupportedException(ExceptionResource.NotSupported_FixedSizeCollection);
        }

        private void InternalClear<T>()
        {
            ThrowHelper.ThrowNotSupportedException(ExceptionResource.NotSupported_ReadOnlyCollection);
        }

        private bool InternalRemove<T>(T item)
        {
            ThrowHelper.ThrowNotSupportedException(ExceptionResource.NotSupported_FixedSizeCollection);
            return false;
        }

        private void InternalInsert<T>(int index, T item)
        {
            ThrowHelper.ThrowNotSupportedException(ExceptionResource.NotSupported_FixedSizeCollection);
        }

        private void InternalRemoveAt<T>(int index)
        {
            ThrowHelper.ThrowNotSupportedException(ExceptionResource.NotSupported_FixedSizeCollection);
        }

        private void ValidateVectorIndex(int index)
        {
            if ((uint)index >= (uint)Length)
            {
                ThrowHelper.ThrowArgumentOutOfRange_IndexMustBeLessException();
            }
        }

        private sealed class ArrayEnumerator : Collections.IEnumerator, IDisposable
        {
            private readonly Array _array;
            private readonly int[] _indices;
            private bool _beforeStart;
            private bool _finished;

            internal ArrayEnumerator(Array array)
            {
                _array = array;
                _indices = new int[array.Rank];
                _beforeStart = true;
                _finished = array.Length == 0;
            }

            public object Current
            {
                get
                {
                    if (_beforeStart || _finished)
                    {
                        throw new InvalidOperationException("Enumeration has not started or has already finished.");
                    }

                    return _array.GetValue(_indices);
                }
            }

            public bool MoveNext()
            {
                if (_finished)
                {
                    return false;
                }

                if (_beforeStart)
                {
                    for (int dimension = 0; dimension < _indices.Length; dimension++)
                    {
                        _indices[dimension] = _array.GetLowerBound(dimension);
                    }

                    _beforeStart = false;
                    return true;
                }

                for (int dimension = _indices.Length - 1; dimension >= 0; dimension--)
                {
                    if (_indices[dimension] < _array.GetUpperBound(dimension))
                    {
                        _indices[dimension]++;
                        return true;
                    }

                    _indices[dimension] = _array.GetLowerBound(dimension);
                }

                _finished = true;
                return false;
            }

            public void Reset()
            {
                _beforeStart = true;
                _finished = _array.Length == 0;
            }

            public void Dispose()
            {
            }
        }

    }
}

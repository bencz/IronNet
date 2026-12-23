using System.Runtime.CompilerServices;

namespace System.Threading
{
    /// <summary>
    /// Provides atomic operations for variables that are shared by multiple threads
    /// </summary>
    public static class Interlocked
    {
        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern int Increment(ref int location);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern long Increment(ref long location);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern int Decrement(ref int location);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern long Decrement(ref long location);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern int Exchange(ref int location1, int value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern long Exchange(ref long location1, long value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern object Exchange(ref object location1, object value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern int CompareExchange(ref int location1, int value, int comparand);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern long CompareExchange(ref long location1, long value, long comparand);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern object CompareExchange(ref object location1, object value, object comparand);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern int Add(ref int location1, int value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern long Add(ref long location1, long value);

        // The reference forms run natively for every T: a class reference is stored like an object.
        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern T Exchange<T>(ref T location1, T value) where T : class;

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern T CompareExchange<T>(ref T location1, T value, T comparand) where T : class;

        // Single, Double and IntPtr go through the integer forms on their bits, so a comparand matches bit for bit
        // (a NaN matches the same NaN, 0.0 does not match -0.0), as in .NET.
        public static unsafe float Exchange(ref float location1, float value)
        {
            fixed (float* p = &location1)
            {
                int result = Exchange(ref *(int*)p, *(int*)&value);
                return *(float*)&result;
            }
        }

        public static unsafe float CompareExchange(ref float location1, float value, float comparand)
        {
            fixed (float* p = &location1)
            {
                int result = CompareExchange(ref *(int*)p, *(int*)&value, *(int*)&comparand);
                return *(float*)&result;
            }
        }

        public static unsafe double Exchange(ref double location1, double value)
        {
            fixed (double* p = &location1)
            {
                long result = Exchange(ref *(long*)p, *(long*)&value);
                return *(double*)&result;
            }
        }

        public static unsafe double CompareExchange(ref double location1, double value, double comparand)
        {
            fixed (double* p = &location1)
            {
                long result = CompareExchange(ref *(long*)p, *(long*)&value, *(long*)&comparand);
                return *(double*)&result;
            }
        }

        public static unsafe IntPtr Exchange(ref IntPtr location1, IntPtr value)
        {
            fixed (IntPtr* p = &location1)
            {
                if (sizeof(IntPtr) == sizeof(int))
                {
                    return new IntPtr(Exchange(ref *(int*)p, value.ToInt32()));
                }
                return new IntPtr(Exchange(ref *(long*)p, value.ToInt64()));
            }
        }

        public static unsafe IntPtr CompareExchange(ref IntPtr location1, IntPtr value, IntPtr comparand)
        {
            fixed (IntPtr* p = &location1)
            {
                if (sizeof(IntPtr) == sizeof(int))
                {
                    return new IntPtr(CompareExchange(ref *(int*)p, value.ToInt32(), comparand.ToInt32()));
                }
                return new IntPtr(CompareExchange(ref *(long*)p, value.ToInt64(), comparand.ToInt64()));
            }
        }

        public static long Read(ref long location)
        {
            return CompareExchange(ref location, 0, 0);
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern void MemoryBarrier();
    }
}

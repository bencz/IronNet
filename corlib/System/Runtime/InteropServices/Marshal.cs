// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0,
// src/coreclr/System.Private.CoreLib/src/System/Runtime/InteropServices/Marshal.CoreCLR.cs (IsPinnable); the rest is
// IronNet's own.

namespace System.Runtime.InteropServices
{
    /// <summary>
    /// Provides a controlled memory buffer for use with unmanaged code
    /// </summary>
    public static class Marshal
    {
        // Whether obj can be pinned by a GCHandle: null, or an object whose fields (or array elements) hold no reference,
        // as CoreCLR's Marshal.IsPinnable decides from MethodTable.ContainsGCPointers.
        internal static bool IsPinnable(object obj) => obj == null || !ContainsReferencesCore(obj);

        [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.InternalCall)]
        private static extern bool ContainsReferencesCore(object obj);

        public static int SizeOf(Type t)
        {
            if (t == null)
                throw new ArgumentNullException("t");

            return SizeOfCore(t);
        }

        public static int SizeOf<T>()
        {
            return SizeOf(typeof(T));
        }

        public static IntPtr AllocHGlobal(int cb)
        {
            if (cb < 0)
                throw new OutOfMemoryException();

            IntPtr allocation = AllocHGlobalCore(cb);
            if (allocation == IntPtr.Zero)
                throw new OutOfMemoryException();

            return allocation;
        }

        [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.InternalCall)]
        public static extern void FreeHGlobal(IntPtr hglobal);

        public static void Copy(byte[] source, int startIndex, IntPtr destination, int length)
        {
            if (source == null)
                throw new ArgumentNullException("source");
            if (startIndex < 0)
                throw new ArgumentOutOfRangeException("startIndex");
            if (length < 0)
                throw new ArgumentOutOfRangeException("length");
            if (startIndex > source.Length - length)
                throw new ArgumentException("The source array does not contain the requested range.");
            if (destination == IntPtr.Zero && length != 0)
                throw new ArgumentNullException("destination");

            CopyToNative(source, startIndex, destination, length);
        }

        public static void Copy(IntPtr source, byte[] destination, int startIndex, int length)
        {
            if (destination == null)
                throw new ArgumentNullException("destination");
            if (startIndex < 0)
                throw new ArgumentOutOfRangeException("startIndex");
            if (length < 0)
                throw new ArgumentOutOfRangeException("length");
            if (startIndex > destination.Length - length)
                throw new ArgumentException("The destination array does not contain the requested range.");
            if (source == IntPtr.Zero && length != 0)
                throw new ArgumentNullException("source");

            CopyFromNative(source, destination, startIndex, length);
        }

        public static string PtrToStringAnsi(IntPtr ptr)
        {
            if (ptr == IntPtr.Zero)
                return null;

            return PtrToStringAnsiCore(ptr);
        }

        public static string PtrToStringUni(IntPtr ptr)
        {
            if (ptr == IntPtr.Zero)
                return null;

            return PtrToStringUniCore(ptr);
        }

        public static IntPtr StringToHGlobalAnsi(string s)
        {
            if (s == null)
                return IntPtr.Zero;

            IntPtr allocation = StringToHGlobalAnsiCore(s);
            if (allocation == IntPtr.Zero)
                throw new OutOfMemoryException();

            return allocation;
        }

        public static IntPtr StringToHGlobalUni(string s)
        {
            if (s == null)
                return IntPtr.Zero;

            IntPtr allocation = StringToHGlobalUniCore(s);
            if (allocation == IntPtr.Zero)
                throw new OutOfMemoryException();

            return allocation;
        }

        [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.InternalCall)]
        public static extern int GetLastWin32Error();

        [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.InternalCall)]
        private static extern int SizeOfCore(Type t);

        [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.InternalCall)]
        private static extern IntPtr AllocHGlobalCore(int cb);

        [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.InternalCall)]
        private static extern void CopyToNative(byte[] source, int startIndex, IntPtr destination, int length);

        [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.InternalCall)]
        private static extern void CopyFromNative(IntPtr source, byte[] destination, int startIndex, int length);

        [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.InternalCall)]
        private static extern string PtrToStringAnsiCore(IntPtr ptr);

        [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.InternalCall)]
        private static extern string PtrToStringUniCore(IntPtr ptr);

        [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.InternalCall)]
        private static extern IntPtr StringToHGlobalAnsiCore(string s);

        [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.InternalCall)]
        private static extern IntPtr StringToHGlobalUniCore(string s);
    }
}

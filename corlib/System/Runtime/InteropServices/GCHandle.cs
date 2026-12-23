// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0,
// src/libraries/System.Private.CoreLib/src/System/Runtime/InteropServices/GCHandle.cs and
// src/coreclr/System.Private.CoreLib/src/System/Runtime/InteropServices/GCHandle.CoreCLR.cs
// (adapted for IronNet: the handle is a value of the collector's handle table (src/gc/handles.c), so the pinned state is
// asked from the table instead of being kept in the value's low bit; every value is checked by the internal calls, so
// using a freed handle throws InvalidOperationException where .NET's behavior is undefined).

using System.Runtime.CompilerServices;
using System.Threading;

namespace System.Runtime.InteropServices
{
    [StructLayout(LayoutKind.Sequential)]
    public struct GCHandle
    {
        // The value of the collector's handle (iron_gc_handle_to_value), 0 when not allocated.
        private IntPtr _handle;

        private GCHandle(object value, GCHandleType type)
        {
            if ((uint)type > (uint)GCHandleType.Pinned)
            {
                throw new ArgumentOutOfRangeException(nameof(type), SR.ArgumentOutOfRange_Enum);
            }

            if (type == GCHandleType.Pinned && !Marshal.IsPinnable(value))
            {
                throw new ArgumentException(SR.ArgumentException_NotIsomorphic, nameof(value));
            }

            _handle = InternalAlloc(value, type);
        }

        private GCHandle(IntPtr handle) => _handle = handle;

        public static GCHandle Alloc(object value) => new GCHandle(value, GCHandleType.Normal);

        public static GCHandle Alloc(object value, GCHandleType type) => new GCHandle(value, type);

        public void Free()
        {
            IntPtr handle = Interlocked.Exchange(ref _handle, IntPtr.Zero);
            ThrowIfInvalid(handle);
            if (!InternalFree(handle))
            {
                ThrowHelper.ThrowInvalidOperationException_HandleIsNotInitialized();
            }
        }

        public object Target
        {
            get
            {
                IntPtr handle = _handle;
                ThrowIfInvalid(handle);
                ThrowIfFreed(handle);
                return InternalGet(handle);
            }
            set
            {
                IntPtr handle = _handle;
                ThrowIfInvalid(handle);

                if (ThrowIfFreed(handle) == GCHandleType.Pinned && !Marshal.IsPinnable(value))
                {
                    throw new ArgumentException(SR.ArgumentException_NotIsomorphic, nameof(value));
                }

                InternalSet(handle, value);
            }
        }

        // The address of the pinned target's data (an array's first element, a string's first character, else its first
        // field), IntPtr.Zero when the target is null.
        public IntPtr AddrOfPinnedObject()
        {
            IntPtr handle = _handle;
            ThrowIfInvalid(handle);

            if (ThrowIfFreed(handle) != GCHandleType.Pinned)
            {
                ThrowHelper.ThrowInvalidOperationException_HandleIsNotPinned();
            }

            return InternalAddrOfPinnedObject(handle);
        }

        public bool IsAllocated => _handle != IntPtr.Zero;

        public static explicit operator GCHandle(IntPtr value) => FromIntPtr(value);

        public static GCHandle FromIntPtr(IntPtr value)
        {
            ThrowIfInvalid(value);
            return new GCHandle(value);
        }

        public static explicit operator IntPtr(GCHandle value) => ToIntPtr(value);

        public static IntPtr ToIntPtr(GCHandle value) => value._handle;

        public override int GetHashCode() => _handle.GetHashCode();

        public override bool Equals(object o) => o is GCHandle other && _handle == other._handle;

        public static bool operator ==(GCHandle a, GCHandle b) => a._handle == b._handle;

        public static bool operator !=(GCHandle a, GCHandle b) => a._handle != b._handle;

        private static void ThrowIfInvalid(IntPtr handle)
        {
            if (handle == IntPtr.Zero)
            {
                ThrowHelper.ThrowInvalidOperationException_HandleIsNotInitialized();
            }
        }

        // The type of handle, which a copy of this GCHandle (or FromIntPtr) may have freed.
        private static GCHandleType ThrowIfFreed(IntPtr handle)
        {
            int type = InternalGetHandleType(handle);
            if (type < 0)
            {
                ThrowHelper.ThrowInvalidOperationException_HandleIsNotInitialized();
            }

            return (GCHandleType)type;
        }

        // A new handle's value; OutOfMemoryException when the handle table cannot grow.
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern IntPtr InternalAlloc(object value, GCHandleType type);

        // False when handle is not an allocated handle.
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern bool InternalFree(IntPtr handle);

        // The target; null once a weak target was collected, or when handle is not an allocated handle.
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern object InternalGet(IntPtr handle);

        // False when handle is not an allocated handle.
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern bool InternalSet(IntPtr handle, object value);

        // The GCHandleType of handle, -1 when it is not an allocated handle.
        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern int InternalGetHandleType(IntPtr handle);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern IntPtr InternalAddrOfPinnedObject(IntPtr handle);
    }
}

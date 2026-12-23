// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/WeakReference.T.cs
// (adapted for IronNet: as WeakReference, the resurrection tracking is its own field, no COM support and no
// serialization members; the finalizer frees the handle, which CoreCLR's collector does for this type itself).

using System.Runtime.InteropServices;

namespace System
{
    public sealed class WeakReference<T> where T : class
    {
        // The weak GC handle, 0 once the finalizer freed it.
        private IntPtr _handle;
        private readonly bool _trackResurrection;

        public WeakReference(T target)
            : this(target, false)
        {
        }

        public WeakReference(T target, bool trackResurrection)
        {
            _trackResurrection = trackResurrection;
            _handle = GCHandle.InternalAlloc(target, trackResurrection ? GCHandleType.WeakTrackResurrection : GCHandleType.Weak);
        }

        public bool TryGetTarget(out T target)
        {
            T o = Target;
            target = o;
            return o != null;
        }

        public void SetTarget(T target)
        {
            IntPtr handle = _handle;
            if (handle == IntPtr.Zero)
            {
                throw new InvalidOperationException(SR.InvalidOperation_HandleIsNotInitialized);
            }

            GCHandle.InternalSet(handle, target);
            GC.KeepAlive(this);
        }

        private T Target
        {
            get
            {
                IntPtr handle = _handle;
                if (handle == IntPtr.Zero)
                {
                    return null;
                }

                T target = (T)GCHandle.InternalGet(handle);
                GC.KeepAlive(this);
                return target;
            }
        }

        ~WeakReference()
        {
            IntPtr handle = _handle;
            if (handle != IntPtr.Zero)
            {
                GCHandle.InternalFree(handle);
                _handle = IntPtr.Zero;
            }
        }
    }
}

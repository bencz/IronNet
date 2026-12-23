// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/WeakReference.cs
// (adapted for IronNet: the handle values of the collector's handle table use every bit, so whether the reference
// tracks resurrection is kept in its own field instead of the handle's low bit; no COM support; the serialization
// members are left out with the rest of System.Runtime.Serialization).

using System.Runtime.InteropServices;

namespace System
{
    public class WeakReference
    {
        // The weak GC handle, 0 once the finalizer freed it.
        private IntPtr _handle;
        private readonly bool _trackResurrection;

        public WeakReference(object target)
            : this(target, false)
        {
        }

        public WeakReference(object target, bool trackResurrection)
        {
            _trackResurrection = trackResurrection;
            _handle = GCHandle.InternalAlloc(target, trackResurrection ? GCHandleType.WeakTrackResurrection : GCHandleType.Weak);
        }

        // Whether the target is tracked until it is collected (true) or only until it is finalized (false).
        public virtual bool TrackResurrection => _trackResurrection;

        internal IntPtr WeakHandle => _handle;

        public virtual bool IsAlive
        {
            get
            {
                IntPtr handle = _handle;
                if (handle == IntPtr.Zero)
                {
                    return false;
                }

                bool result = GCHandle.InternalGet(handle) != null;
                GC.KeepAlive(this);
                return result;
            }
        }

        public virtual object Target
        {
            get
            {
                IntPtr handle = _handle;
                if (handle == IntPtr.Zero)
                {
                    return null;
                }

                object target = GCHandle.InternalGet(handle);
                GC.KeepAlive(this);
                return target;
            }
            set
            {
                IntPtr handle = _handle;
                if (handle == IntPtr.Zero)
                {
                    throw new InvalidOperationException(SR.InvalidOperation_HandleIsNotInitialized);
                }

                GCHandle.InternalSet(handle, value);
                GC.KeepAlive(this);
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

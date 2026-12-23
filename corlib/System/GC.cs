// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/coreclr/System.Private.CoreLib/src/System/GC.CoreCLR.cs
// (the argument checks of GetGeneration, SuppressFinalize and ReRegisterForFinalize, and GetGeneration(WeakReference));
// the rest is IronNet's own, over internal calls to its collector.

using System.Runtime.CompilerServices;

namespace System
{
    /// <summary>
    /// Controls the system garbage collector
    /// </summary>
    public static class GC
    {
        /// <summary>
        /// Forces an immediate garbage collection of all generations
        /// </summary>
        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern void Collect();

        /// <summary>
        /// Forces an immediate garbage collection from generation 0 through a specified generation
        /// </summary>
        public static void Collect(int generation)
        {
            Collect(generation, GCCollectionMode.Default);
        }

        public static void Collect(int generation, GCCollectionMode mode)
        {
            Collect(generation, mode, true);
        }

        public static void Collect(int generation, GCCollectionMode mode, bool blocking)
        {
            bool aggressive = generation == MaxGeneration && mode == GCCollectionMode.Aggressive;
            Collect(generation, mode, blocking, aggressive);
        }

        // The argument checks of .NET (src/coreclr/System.Private.CoreLib/src/System/GC.CoreCLR.cs, v10.0.0). The
        // collector has one generation and always collects, blocking and in full: an optimized or non-blocking request
        // lets .NET choose, and a full blocking collection is one of its choices.
        public static void Collect(int generation, GCCollectionMode mode, bool blocking, bool compacting)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(generation);

            if ((mode < GCCollectionMode.Default) || (mode > GCCollectionMode.Aggressive))
            {
                throw new ArgumentOutOfRangeException(nameof(mode), SR.ArgumentOutOfRange_Enum);
            }

            if (mode == GCCollectionMode.Aggressive)
            {
                if (generation != MaxGeneration)
                {
                    throw new ArgumentException(SR.Argument_AggressiveGCRequiresMaxGeneration, nameof(generation));
                }
                if (!blocking)
                {
                    throw new ArgumentException(SR.Argument_AggressiveGCRequiresBlocking, nameof(blocking));
                }
                if (!compacting)
                {
                    throw new ArgumentException(SR.Argument_AggressiveGCRequiresCompacting, nameof(compacting));
                }
            }

            Collect();
        }

        /// <summary>
        /// Retrieves the number of bytes currently thought to be allocated
        /// </summary>
        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern long GetTotalMemory(bool forceFullCollection);

        /// <summary>
        /// Requests that the system not call the finalizer for the specified object
        /// </summary>
        public static void SuppressFinalize(object obj)
        {
            ArgumentNullException.ThrowIfNull(obj);
            SuppressFinalizeInternal(obj);
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void SuppressFinalizeInternal(object obj);

        /// <summary>
        /// Requests that the system call the finalizer for the specified object
        /// </summary>
        public static void ReRegisterForFinalize(object obj)
        {
            ArgumentNullException.ThrowIfNull(obj);
            ReRegisterForFinalizeInternal(obj);
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void ReRegisterForFinalizeInternal(object obj);

        /// <summary>
        /// Suspends the current thread until the thread that is processing the queue of finalizers has emptied that queue
        /// </summary>
        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern void WaitForPendingFinalizers();

        /// <summary>
        /// References the specified object, preventing garbage collection until after this method returns
        /// </summary>
        public static void KeepAlive(object obj)
        {
            // This method exists to prevent the JIT from optimizing away the reference
        }

        /// <summary>
        /// Returns the current generation number of the specified object
        /// </summary>
        public static int GetGeneration(object obj)
        {
            ArgumentNullException.ThrowIfNull(obj);
            return 0; // Simple GC has no generations
        }

        // The generation of wo's target; a null wo throws NullReferenceException, as on .NET.
        public static int GetGeneration(WeakReference wo)
        {
            object obj = System.Runtime.InteropServices.GCHandle.InternalGet(wo.WeakHandle);
            KeepAlive(wo);

            ArgumentNullException.ThrowIfNull(obj, nameof(wo));

            return GetGeneration(obj);
        }

        /// <summary>
        /// Returns the maximum number of generations the system currently supports
        /// </summary>
        public static int MaxGeneration => 0;
    }
}

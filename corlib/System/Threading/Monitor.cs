using System.Runtime.CompilerServices;

namespace System.Threading
{
    /// <summary>
    /// Provides a mechanism that synchronizes access to objects
    /// </summary>
    public static class Monitor
    {
        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern void Enter(object obj);

        public static void Enter(object obj, ref bool lockTaken)
        {
            ThrowIfLockTaken(lockTaken);
            Enter(obj);
            lockTaken = true;
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern void Exit(object obj);

        public static bool TryEnter(object obj)
        {
            return TryEnter(obj, 0);
        }

        public static void TryEnter(object obj, ref bool lockTaken)
        {
            ThrowIfLockTaken(lockTaken);
            lockTaken = TryEnter(obj, 0);
        }

        public static void TryEnter(object obj, int millisecondsTimeout, ref bool lockTaken)
        {
            ThrowIfLockTaken(lockTaken);
            lockTaken = TryEnter(obj, millisecondsTimeout);
        }

        public static void TryEnter(object obj, TimeSpan timeout, ref bool lockTaken)
        {
            ThrowIfLockTaken(lockTaken);
            lockTaken = TryEnter(obj, MillisecondsTimeoutFromTimeSpan(timeout));
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern bool TryEnter(object obj, int millisecondsTimeout);

        public static bool TryEnter(object obj, TimeSpan timeout)
        {
            return TryEnter(obj, MillisecondsTimeoutFromTimeSpan(timeout));
        }

        public static bool Wait(object obj)
        {
            return Wait(obj, -1);
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern bool Wait(object obj, int millisecondsTimeout);

        // exitContext only concerns .NET Framework remoting contexts and is ignored there too.
        public static bool Wait(object obj, int millisecondsTimeout, bool exitContext)
        {
            return Wait(obj, millisecondsTimeout);
        }

        public static bool Wait(object obj, TimeSpan timeout)
        {
            return Wait(obj, MillisecondsTimeoutFromTimeSpan(timeout));
        }

        public static bool Wait(object obj, TimeSpan timeout, bool exitContext)
        {
            return Wait(obj, MillisecondsTimeoutFromTimeSpan(timeout));
        }

        private static void ThrowIfLockTaken(bool lockTaken)
        {
            if (lockTaken)
            {
                throw new ArgumentException(SR.Argument_MustBeFalse, nameof(lockTaken));
            }
        }

        // .NET's WaitHandle.ToTimeoutMilliseconds: -1 milliseconds waits forever.
        internal static int MillisecondsTimeoutFromTimeSpan(TimeSpan timeout)
        {
            long timeoutMilliseconds = (long)timeout.TotalMilliseconds;
            ArgumentOutOfRangeException.ThrowIfLessThan(timeoutMilliseconds, -1, nameof(timeout));
            ArgumentOutOfRangeException.ThrowIfGreaterThan(timeoutMilliseconds, int.MaxValue, nameof(timeout));
            return (int)timeoutMilliseconds;
        }

        public static bool IsEntered(object obj)
        {
            ArgumentNullException.ThrowIfNull(obj);
            return IsEnteredCore(obj);
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern bool IsEnteredCore(object obj);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern void Pulse(object obj);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern void PulseAll(object obj);
    }
}

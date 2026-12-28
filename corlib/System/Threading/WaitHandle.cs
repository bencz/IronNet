using System.Runtime.CompilerServices;

namespace System.Threading
{
    /// <summary>
    /// Encapsulates operating system-specific objects that wait for exclusive access to shared resources
    /// </summary>
    public abstract class WaitHandle : IDisposable
    {
        public const int WaitTimeout = 258;

        public virtual bool WaitOne()
        {
            return WaitOne(-1);
        }

        public abstract bool WaitOne(int millisecondsTimeout);

        public virtual bool WaitOne(TimeSpan timeout)
        {
            return WaitOne((int)timeout.TotalMilliseconds);
        }

        public virtual void Close()
        {
            Dispose();
        }

        public void Dispose()
        {
            Dispose(true);
            GC.SuppressFinalize(this);
        }

        protected virtual void Dispose(bool disposing)
        {
        }

        internal static void ValidateTimeout(int millisecondsTimeout)
        {
            if (millisecondsTimeout < -1)
            {
                throw new ArgumentOutOfRangeException("millisecondsTimeout");
            }
        }

        // What remains of a timeout of millisecondsTimeout started at Environment.TickCount start: -1 for an infinite one,
        // 0 once it elapsed. The difference of two tick counts stays right across their wrap.
        internal static int RemainingTimeout(int start, int millisecondsTimeout)
        {
            if (millisecondsTimeout < 0)
            {
                return -1;
            }

            uint elapsed = (uint)(Environment.TickCount - start);
            if (elapsed >= (uint)millisecondsTimeout)
            {
                return 0;
            }

            return millisecondsTimeout - (int)elapsed;
        }
    }
}

using System.Runtime.CompilerServices;

namespace System.Threading
{
    /// <summary>
    /// A synchronization primitive that can also be used for interprocess synchronization
    /// </summary>
    public sealed class Mutex : WaitHandle
    {
        private readonly object _gate = new object();

        public Mutex() : this(false)
        {
        }

        public Mutex(bool initiallyOwned)
        {
            if (initiallyOwned)
            {
                Monitor.Enter(_gate);
            }
        }

        public void ReleaseMutex()
        {
            Monitor.Exit(_gate);
        }

        public override bool WaitOne(int millisecondsTimeout)
        {
            ValidateTimeout(millisecondsTimeout);
            return Monitor.TryEnter(_gate, millisecondsTimeout);
        }
    }
}

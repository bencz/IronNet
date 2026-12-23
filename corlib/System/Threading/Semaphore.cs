using System.Runtime.CompilerServices;

namespace System.Threading
{
    /// <summary>
    /// Limits the number of threads that can access a resource concurrently
    /// </summary>
    public sealed class Semaphore : WaitHandle
    {
        private readonly object _gate = new object();
        private int _currentCount;
        private int _maximumCount;

        public Semaphore(int initialCount, int maximumCount)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(initialCount);
            ArgumentOutOfRangeException.ThrowIfNegativeOrZero(maximumCount);
            if (initialCount > maximumCount)
            {
                throw new ArgumentException(SR.Argument_SemaphoreInitialMaximum);
            }

            _currentCount = initialCount;
            _maximumCount = maximumCount;
        }

        public int Release()
        {
            return Release(1);
        }

        public int Release(int releaseCount)
        {
            ArgumentOutOfRangeException.ThrowIfNegativeOrZero(releaseCount);

            Monitor.Enter(_gate);
            int previousCount = _currentCount;
            if (releaseCount > _maximumCount - _currentCount)
            {
                Monitor.Exit(_gate);
                throw new SemaphoreFullException();
            }

            _currentCount += releaseCount;
            Monitor.PulseAll(_gate);
            Monitor.Exit(_gate);
            return previousCount;
        }

        public override bool WaitOne(int millisecondsTimeout)
        {
            ValidateTimeout(millisecondsTimeout);
            int start = Environment.TickCount;

            Monitor.Enter(_gate);
            while (_currentCount <= 0)
            {
                int remaining = RemainingTimeout(start, millisecondsTimeout);
                if (remaining == 0 || !Monitor.Wait(_gate, remaining))
                {
                    Monitor.Exit(_gate);
                    return false;
                }
            }

            _currentCount--;
            Monitor.Exit(_gate);
            return true;
        }
    }
}

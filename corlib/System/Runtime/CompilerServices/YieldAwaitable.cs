using System.Threading;
using System.Threading.Tasks;

namespace System.Runtime.CompilerServices
{
    public struct YieldAwaitable
    {
        public YieldAwaiter GetAwaiter()
        {
            return new YieldAwaiter();
        }

        public struct YieldAwaiter : ICriticalNotifyCompletion
        {
            public bool IsCompleted => false;

            public void GetResult()
            {
            }

            public void OnCompleted(Action continuation)
            {
                if (continuation == null)
                {
                    throw new ArgumentNullException("continuation");
                }

                // As in .NET's YieldAwaiter, only the thread-pool path flows the ExecutionContext: a continuation posted to
                // a SynchronizationContext runs without it.
                SynchronizationContext current = SynchronizationContext.Current;
                bool posted = current != null && current.GetType() != typeof(SynchronizationContext);
                new AsyncContinuation(continuation, true, !posted).Schedule();
            }

            public void UnsafeOnCompleted(Action continuation)
            {
                if (continuation == null)
                {
                    throw new ArgumentNullException("continuation");
                }

                new AsyncContinuation(continuation, true, false).Schedule();
            }
        }
    }
}

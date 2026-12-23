using System.Threading;
using System.Threading.Tasks;

namespace System.Runtime.CompilerServices
{
    public struct TaskAwaiter : ICriticalNotifyCompletion
    {
        private readonly Task _task;

        internal TaskAwaiter(Task task)
        {
            _task = task;
        }

        public bool IsCompleted => _task.IsCompleted;

        public void GetResult()
        {
            _task.GetResultForAwaiter();
        }

        public void OnCompleted(Action continuation)
        {
            _task.RegisterAwaitContinuation(continuation, true, true);
        }

        public void UnsafeOnCompleted(Action continuation)
        {
            _task.RegisterAwaitContinuation(continuation, true, false);
        }
    }

    public struct TaskAwaiter<TResult> : ICriticalNotifyCompletion
    {
        private readonly Task<TResult> _task;

        internal TaskAwaiter(Task<TResult> task)
        {
            _task = task;
        }

        public bool IsCompleted => _task.IsCompleted;

        public TResult GetResult()
        {
            return _task.GetResultValue();
        }

        public void OnCompleted(Action continuation)
        {
            if (continuation == null)
            {
                throw new ArgumentNullException("continuation");
            }

            _task.RegisterAwaitContinuation(continuation, true, true);
        }

        public void UnsafeOnCompleted(Action continuation)
        {
            if (continuation == null)
            {
                throw new ArgumentNullException("continuation");
            }

            _task.RegisterAwaitContinuation(continuation, true, false);
        }
    }
}

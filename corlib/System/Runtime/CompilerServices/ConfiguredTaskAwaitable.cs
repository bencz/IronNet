using System.Threading;
using System.Threading.Tasks;

namespace System.Runtime.CompilerServices
{
    public struct ConfiguredTaskAwaitable
    {
        private readonly Task _task;
        private readonly bool _continueOnCapturedContext;

        internal ConfiguredTaskAwaitable(Task task, bool continueOnCapturedContext)
        {
            _task = task;
            _continueOnCapturedContext = continueOnCapturedContext;
        }

        public ConfiguredTaskAwaiter GetAwaiter()
        {
            return new ConfiguredTaskAwaiter(_task, _continueOnCapturedContext);
        }

        public struct ConfiguredTaskAwaiter : ICriticalNotifyCompletion
        {
            private readonly Task _task;
            private readonly bool _continueOnCapturedContext;

            internal ConfiguredTaskAwaiter(Task task, bool continueOnCapturedContext)
            {
                _task = task;
                _continueOnCapturedContext = continueOnCapturedContext;
            }

            public bool IsCompleted => _task.IsCompleted;

            public void GetResult()
            {
                _task.GetResultForAwaiter();
            }

            public void OnCompleted(Action continuation)
            {
                _task.RegisterAwaitContinuation(continuation, _continueOnCapturedContext, true);
            }

            public void UnsafeOnCompleted(Action continuation)
            {
                _task.RegisterAwaitContinuation(continuation, _continueOnCapturedContext, false);
            }
        }
    }

    public struct ConfiguredTaskAwaitable<TResult>
    {
        private readonly Task<TResult> _task;
        private readonly bool _continueOnCapturedContext;

        internal ConfiguredTaskAwaitable(Task<TResult> task, bool continueOnCapturedContext)
        {
            _task = task;
            _continueOnCapturedContext = continueOnCapturedContext;
        }

        public ConfiguredTaskAwaiter GetAwaiter()
        {
            return new ConfiguredTaskAwaiter(_task, _continueOnCapturedContext);
        }

        public struct ConfiguredTaskAwaiter : ICriticalNotifyCompletion
        {
            private readonly Task<TResult> _task;
            private readonly bool _continueOnCapturedContext;

            internal ConfiguredTaskAwaiter(Task<TResult> task, bool continueOnCapturedContext)
            {
                _task = task;
                _continueOnCapturedContext = continueOnCapturedContext;
            }

            public bool IsCompleted => _task.IsCompleted;

            public TResult GetResult()
            {
                return _task.GetResultValue();
            }

            public void OnCompleted(Action continuation)
            {
                _task.RegisterAwaitContinuation(continuation, _continueOnCapturedContext, true);
            }

            public void UnsafeOnCompleted(Action continuation)
            {
                _task.RegisterAwaitContinuation(continuation, _continueOnCapturedContext, false);
            }
        }
    }
}

using System.Threading;
using System.Threading.Tasks;

namespace System.Runtime.CompilerServices
{
    // The awaits go through a task builder, whose state-machine box restores the ExecutionContext of each await, as in
    // .NET; the box completes when the method does and nothing observes it.
    public struct AsyncVoidMethodBuilder
    {
        private SynchronizationContext _context;
        private AsyncTaskMethodBuilder<VoidTaskResult> _builder;

        public static AsyncVoidMethodBuilder Create()
        {
            AsyncVoidMethodBuilder builder = new AsyncVoidMethodBuilder();
            builder._context = SynchronizationContext.Current;
            if (builder._context != null)
            {
                builder._context.OperationStarted();
            }

            return builder;
        }

        public void SetResult()
        {
            NotifyCompletion();
            CompleteBox();
        }

        private void CompleteBox()
        {
            if (_builder.HasTask)
            {
                _builder.SetResult(default(VoidTaskResult));
            }
        }

        private void NotifyCompletion()
        {
            if (_context != null)
            {
                try
                {
                    _context.OperationCompleted();
                }
                catch (Exception exception)
                {
                    AsyncContinuation.ThrowAsync(exception, null);
                }
            }
        }

        public void SetException(Exception exception)
        {
            if (exception == null)
            {
                throw new ArgumentNullException("exception");
            }

            try
            {
                AsyncContinuation.ThrowAsync(exception, _context);
            }
            finally
            {
                NotifyCompletion();
            }
            CompleteBox();
        }

        public void SetStateMachine(IAsyncStateMachine stateMachine)
        {
            if (stateMachine == null)
            {
                throw new ArgumentNullException("stateMachine");
            }
        }

        public void Start<TStateMachine>(ref TStateMachine stateMachine) where TStateMachine : IAsyncStateMachine
        {
            AsyncContinuation.Start(ref stateMachine);
        }

        public void AwaitOnCompleted<TAwaiter, TStateMachine>(ref TAwaiter awaiter, ref TStateMachine stateMachine)
            where TAwaiter : INotifyCompletion
            where TStateMachine : IAsyncStateMachine
        {
            _builder.AwaitOnCompleted(ref awaiter, ref stateMachine);
        }

        public void AwaitUnsafeOnCompleted<TAwaiter, TStateMachine>(ref TAwaiter awaiter, ref TStateMachine stateMachine)
            where TAwaiter : ICriticalNotifyCompletion
            where TStateMachine : IAsyncStateMachine
        {
            _builder.AwaitUnsafeOnCompleted(ref awaiter, ref stateMachine);
        }
    }
}

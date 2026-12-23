using System.Threading;
using System.Threading.Tasks;

namespace System.Runtime.CompilerServices
{
    public struct AsyncVoidMethodBuilder
    {
        private SynchronizationContext _context;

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
            IAsyncStateMachine boxedStateMachine = stateMachine;
            awaiter.OnCompleted(boxedStateMachine.MoveNext);
        }

        public void AwaitUnsafeOnCompleted<TAwaiter, TStateMachine>(ref TAwaiter awaiter, ref TStateMachine stateMachine)
            where TAwaiter : ICriticalNotifyCompletion
            where TStateMachine : IAsyncStateMachine
        {
            IAsyncStateMachine boxedStateMachine = stateMachine;
            awaiter.UnsafeOnCompleted(boxedStateMachine.MoveNext);
        }
    }
}

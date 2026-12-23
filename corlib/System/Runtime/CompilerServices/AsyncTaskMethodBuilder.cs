using System.Threading;
using System.Threading.Tasks;

namespace System.Runtime.CompilerServices
{
    public struct AsyncTaskMethodBuilder
    {
        private TaskCompletionSource<object> _source;

        public static AsyncTaskMethodBuilder Create()
        {
            AsyncTaskMethodBuilder builder = new AsyncTaskMethodBuilder();
            builder._source = new TaskCompletionSource<object>();
            return builder;
        }

        public Task Task => _source.Task;

        public void SetResult()
        {
            _source.SetResult(null);
        }

        public void SetException(Exception exception)
        {
            OperationCanceledException cancellation = exception as OperationCanceledException;
            if (cancellation != null)
            {
                _source.SetCanceled(cancellation.CancellationToken);
            }
            else
            {
                _source.SetException(exception);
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

    public struct AsyncTaskMethodBuilder<TResult>
    {
        private TaskCompletionSource<TResult> _source;

        public static AsyncTaskMethodBuilder<TResult> Create()
        {
            AsyncTaskMethodBuilder<TResult> builder = new AsyncTaskMethodBuilder<TResult>();
            builder._source = new TaskCompletionSource<TResult>();
            return builder;
        }

        public Task<TResult> Task => _source.Task;

        public void SetResult(TResult result)
        {
            _source.SetResult(result);
        }

        public void SetException(Exception exception)
        {
            OperationCanceledException cancellation = exception as OperationCanceledException;
            if (cancellation != null)
            {
                _source.SetCanceled(cancellation.CancellationToken);
            }
            else
            {
                _source.SetException(exception);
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

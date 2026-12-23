// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Runtime/CompilerServices/AsyncTaskMethodBuilderT.cs
// (adapted for IronNet: no event tracing or debugger notifications).

using System.Threading;
using System.Threading.Tasks;

namespace System.Runtime.CompilerServices
{
    // The task is created only when it is needed: a method that completes synchronously gets the task of
    // Task.FromResult (a cached one for common results), and a method that suspends gets an AsyncStateMachineBox at its
    // first suspension, which holds the state machine for the rest of the method.
    public struct AsyncTaskMethodBuilder<TResult>
    {
        private Task<TResult> _task;

        public static AsyncTaskMethodBuilder<TResult> Create()
        {
            return default(AsyncTaskMethodBuilder<TResult>);
        }

        public Task<TResult> Task => _task ?? InitializeTaskAsPromise();

        // Whether the task exists: the method suspended, failed or read Task (AsyncValueTaskMethodBuilder<TResult>).
        internal bool HasTask => _task != null;

        private Task<TResult> InitializeTaskAsPromise()
        {
            _task = new Task<TResult>(true);
            return _task;
        }

        public void SetResult(TResult result)
        {
            if (_task == null)
            {
                _task = TaskCache<TResult>.FromResult(result);
            }
            else if (!_task.TrySetResult(result))
            {
                throw new InvalidOperationException("An attempt was made to transition a task to a final state when it had already completed.");
            }
        }

        public void SetException(Exception exception)
        {
            if (exception == null)
            {
                throw new ArgumentNullException("exception");
            }

            Task<TResult> task = _task ?? InitializeTaskAsPromise();
            OperationCanceledException cancellation = exception as OperationCanceledException;
            bool completed = cancellation != null ? task.TrySetCanceled(cancellation.CancellationToken, cancellation) : task.TrySetException(exception);
            if (!completed)
            {
                throw new InvalidOperationException("An attempt was made to transition a task to a final state when it had already completed.");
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
            awaiter.OnCompleted(GetStateMachineBox(ref stateMachine).MoveNextAction);
        }

        public void AwaitUnsafeOnCompleted<TAwaiter, TStateMachine>(ref TAwaiter awaiter, ref TStateMachine stateMachine)
            where TAwaiter : ICriticalNotifyCompletion
            where TStateMachine : IAsyncStateMachine
        {
            awaiter.UnsafeOnCompleted(GetStateMachineBox(ref stateMachine).MoveNextAction);
        }

        // The box records the ExecutionContext of every await, which its MoveNext restores (.NET's GetStateMachineBox).
        private AsyncStateMachineBox<TResult, TStateMachine> GetStateMachineBox<TStateMachine>(ref TStateMachine stateMachine)
            where TStateMachine : IAsyncStateMachine
        {
            ExecutionContext currentContext = ExecutionContext.Capture();
            AsyncStateMachineBox<TResult, TStateMachine> box = _task as AsyncStateMachineBox<TResult, TStateMachine>;
            if (box != null)
            {
                if (box.Context != currentContext)
                {
                    box.Context = currentContext;
                }
                return box;
            }

            // The task field is set before the state machine is copied into the box: the state machine holds this builder,
            // so the copy in the box refers to the box too.
            box = new AsyncStateMachineBox<TResult, TStateMachine>();
            _task = box;
            box.StateMachine = stateMachine;
            box.Context = currentContext;
            return box;
        }
    }
}

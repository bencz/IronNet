// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Runtime/CompilerServices/AsyncTaskMethodBuilderT.cs
// (AsyncStateMachineBox, adapted for IronNet: no event tracing or debugger support; MoveNext switches and restores the
// ExecutionContext itself instead of through ExecutionContext.RunInternal).

using System.Threading;
using System.Threading.Tasks;

namespace System.Runtime.CompilerServices
{
    // The task of an async method that suspended, holding the state machine: created at the first await that suspends,
    // it is the task the method returns, and its MoveNext delegate is the continuation of every await.
    internal sealed class AsyncStateMachineBox<TResult, TStateMachine> : Task<TResult>
        where TStateMachine : IAsyncStateMachine
    {
        internal TStateMachine StateMachine;

        // The ExecutionContext of the latest await (null when its flow was suppressed), set by the builder.
        internal ExecutionContext Context;
        private Action _moveNextAction;

        internal AsyncStateMachineBox()
        {
        }

        internal Action MoveNextAction => _moveNextAction ?? CreateMoveNextAction();

        // Creating the delegate (ldftn) sits in its own method so that reading the cached one stays on IronIR, which does not
        // translate ldftn.
        private Action CreateMoveNextAction()
        {
            _moveNextAction = MoveNext;
            return _moveNextAction;
        }

        // Resumes the method under the context of its await and then puts back the thread's contexts, as
        // ExecutionContext.RunInternal does. Its try/finally is left out only while IronIR does not translate methods
        // with exception clauses (managed-corlib.md lists this divergence); a compiler-generated MoveNext catches every
        // exception of the method, so only a throwing builder leaves the contexts changed. The default context, the
        // common case, switches nothing.
        private void MoveNext()
        {
            ExecutionContext context = Context;
            if (context == null)
            {
                StateMachine.MoveNext();
            }
            else
            {
                Thread currentThread = Thread.CurrentThread;
                ExecutionContext previousExecutionContext = currentThread._executionContext;
                SynchronizationContext previousSynchronizationContext = currentThread._synchronizationContext;
                ExecutionContext.RestoreInternal(currentThread, context);

                StateMachine.MoveNext();

                ExecutionContext.RestoreContexts(currentThread, previousExecutionContext, previousSynchronizationContext);
            }

            // The completed method no longer needs its locals or its context; releasing them keeps the task from holding
            // them alive.
            if (IsCompleted)
            {
                StateMachine = default(TStateMachine);
                Context = null;
            }
        }
    }
}

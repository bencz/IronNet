using System.Threading;

namespace System.Runtime.CompilerServices
{
    // One await continuation: a task keeps it among its continuations (Task.RunContinuation schedules it), and it runs
    // on the captured SynchronizationContext or as a thread-pool work item. An awaiter's OnCompleted flows the
    // ExecutionContext through it; UnsafeOnCompleted does not, and the builders' continuations (the state-machine box's
    // MoveNext) restore the context of the await themselves.
    internal sealed class AsyncContinuation : IThreadPoolWorkItem
    {
        private static readonly SendOrPostCallback s_postCallback = RunPosted;
        private static readonly ContextCallback s_invokeCallback = state => ((Action)state)();
        private static readonly ContextCallback s_postCallbackUnderContext = state => ((AsyncContinuation)state).Post();

        private readonly Action _continuation;
        private readonly SynchronizationContext _context;

        // Captured when the context flows; null otherwise, or when its flow was suppressed.
        private readonly ExecutionContext _executionContext;

        internal AsyncContinuation(Action continuation, bool continueOnCapturedContext, bool flowExecutionContext)
        {
            if (continuation == null)
            {
                throw new ArgumentNullException("continuation");
            }

            _continuation = continuation;
            if (flowExecutionContext)
            {
                _executionContext = ExecutionContext.Capture();
            }
            SynchronizationContext context = continueOnCapturedContext ? SynchronizationContext.Current : null;
            if (context != null && context.GetType() != typeof(SynchronizationContext))
            {
                _context = context;
            }
        }

        // A continuation posted to a SynchronizationContext runs as the context runs it; only the Post call runs under the
        // captured ExecutionContext, as in .NET's SynchronizationContextAwaitTaskContinuation.
        internal void Schedule()
        {
            if (_context != null)
            {
                ExecutionContext executionContext = _executionContext;
                if (executionContext == null)
                {
                    Post();
                }
                else
                {
                    ExecutionContext.RunInternal(executionContext, s_postCallbackUnderContext, this);
                }
            }
            else
            {
                ThreadPool.UnsafeQueueUserWorkItemInternal(this);
            }
        }

        // A pool thread starts each work item on the default contexts (ThreadPool's worker resets them).
        void IThreadPoolWorkItem.Execute()
        {
            Invoke();
        }

        // Runs the continuation of a task that completed on this thread: inline when canInline and this thread is where it
        // may run (its captured context is current, or without one no other than the default context is), otherwise
        // scheduled, as .NET's await continuations do.
        internal void RunOrSchedule(bool canInline)
        {
            if (canInline)
            {
                SynchronizationContext current = SynchronizationContext.Current;
                bool here = _context != null ? current == _context : current == null || current.GetType() == typeof(SynchronizationContext);
                if (here)
                {
                    try
                    {
                        Invoke();
                    }
                    catch (Exception exception)
                    {
                        // Not the completing code's failure: it surfaces where a scheduled continuation's would.
                        ThrowAsync(exception, null);
                    }
                    return;
                }
            }
            Schedule();
        }

        private void Post()
        {
            try
            {
                _context.Post(s_postCallback, this);
            }
            catch (Exception exception)
            {
                ThrowAsync(exception, null);
            }
        }

        // Runs on the captured context, which sets the current SynchronizationContext itself when it wants it, as in .NET.
        private static void RunPosted(object state)
        {
            ((AsyncContinuation)state)._continuation();
        }

        private void Invoke()
        {
            ExecutionContext context = _executionContext;
            if (context == null)
            {
                _continuation();
            }
            else
            {
                ExecutionContext.RunInternal(context, s_invokeCallback, _continuation);
            }
        }

        internal static void ThrowAsync(Exception exception, SynchronizationContext context)
        {
            if (context != null)
            {
                try
                {
                    context.Post(state => { throw (Exception)state; }, exception);
                    return;
                }
                catch (Exception dispatchException)
                {
                    exception = new AggregateException(new Exception[] { exception, dispatchException });
                }
            }

            // An exception thrown on a pool thread ends the process, as .NET's ThrowAsync does.
            ThreadPool.UnsafeQueueUserWorkItem(state => throw (Exception)state, exception);
        }

        // Runs the method up to its first suspension; the ExecutionContext and SynchronizationContext it changes there do not
        // leak to the caller, as in .NET. .NET's try/finally is left out only while IronIR does not translate methods with
        // exception clauses (managed-corlib.md lists this divergence), so a builder that throws (misuse) leaves them changed.
        internal static void Start<TStateMachine>(ref TStateMachine stateMachine) where TStateMachine : IAsyncStateMachine
        {
            if (IsReferenceType<TStateMachine>.Value && (object)stateMachine == null)
            {
                throw new ArgumentNullException("stateMachine");
            }

            Thread currentThread = Thread.CurrentThread;
            ExecutionContext previousExecutionContext = currentThread._executionContext;
            SynchronizationContext previousSynchronizationContext = currentThread._synchronizationContext;

            stateMachine.MoveNext();

            ExecutionContext.RestoreContexts(currentThread, previousExecutionContext, previousSynchronizationContext);
        }

        // Whether T is a reference type, so that the null check of Start boxes nothing for a struct state machine.
        private static class IsReferenceType<T>
        {
            internal static readonly bool Value = !typeof(T).IsValueType;
        }
    }
}

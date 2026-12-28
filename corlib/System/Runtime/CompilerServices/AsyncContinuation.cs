using System.Threading;
using System.Threading.Tasks;

namespace System.Runtime.CompilerServices
{
    // One await continuation, .NET's AwaitTaskContinuation family in one class: a task keeps it among its continuations
    // (Task.RunContinuation runs it), and it runs on the captured SynchronizationContext, else as a task of the captured
    // non-default TaskScheduler, else as a thread-pool work item. An awaiter's OnCompleted flows the ExecutionContext
    // through it; UnsafeOnCompleted does not, and the builders' continuations (the state-machine box's MoveNext) restore
    // the context of the await themselves.
    internal sealed class AsyncContinuation : IThreadPoolWorkItem
    {
        private static readonly SendOrPostCallback s_postCallback = RunPosted;
        private static readonly ContextCallback s_invokeCallback = state => ((Action)state)();
        private static readonly ContextCallback s_postCallbackUnderContext = state => ((AsyncContinuation)state).Post();
        private static readonly Action<object> s_runOnScheduler = RunOnScheduler;

        private readonly Action _continuation;
        private readonly SynchronizationContext _context;
        private readonly TaskScheduler _scheduler;

        // Captured when the context flows; null otherwise, or when its flow was suppressed.
        private readonly ExecutionContext _executionContext;

        // Captures as .NET's Task.SetContinuationForAwait: a SynchronizationContext of a derived type first, then the
        // TaskScheduler of the running task when it is not the default one.
        internal AsyncContinuation(Action continuation, bool continueOnCapturedContext, bool flowExecutionContext)
        {
            if (continuation == null)
            {
                throw new ArgumentNullException(nameof(continuation));
            }

            _continuation = continuation;
            if (flowExecutionContext)
            {
                _executionContext = ExecutionContext.Capture();
            }
            if (continueOnCapturedContext)
            {
                SynchronizationContext context = CurrentCapturableContext();
                if (context != null)
                {
                    _context = context;
                }
                else
                {
                    TaskScheduler scheduler = TaskScheduler.InternalCurrent;
                    if (scheduler != null && scheduler != TaskScheduler.Default)
                    {
                        _scheduler = scheduler;
                    }
                }
            }
        }

        // Runs the continuation elsewhere: posted to its context (only the Post call runs under the captured
        // ExecutionContext, as in .NET's SynchronizationContextAwaitTaskContinuation), started on its scheduler, or queued
        // to the thread pool.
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
            else if (_scheduler != null)
            {
                try
                {
                    CreateSchedulerTask().ScheduleAndStart(false);
                }
                catch (TaskSchedulerException)
                {
                    // ScheduleAndStart faulted the task already.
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
        // may run, otherwise scheduled. A continuation for a context runs inline only on that context; one for a scheduler
        // only from a task of that scheduler or a pool thread, and only when the scheduler agrees; any other only where
        // neither a non-default context nor a non-default scheduler is current (.NET's IsValidLocationForInlining).
        internal void RunOrSchedule(bool canInline)
        {
            if (_scheduler != null)
            {
                Task task = CreateSchedulerTask();
                if (canInline && (TaskScheduler.InternalCurrent == _scheduler || Thread.CurrentThread._isThreadPoolThread))
                {
                    TaskContinuation.InlineIfPossibleOrElseQueue(task, false);
                }
                else
                {
                    try
                    {
                        task.ScheduleAndStart(false);
                    }
                    catch (TaskSchedulerException)
                    {
                        // ScheduleAndStart faulted the task already.
                    }
                }

                return;
            }

            if (canInline && (_context != null ? SynchronizationContext.Current == _context : IsValidLocationForInlining))
            {
                RunInline();
                return;
            }

            Schedule();
        }

        private static bool IsValidLocationForInlining
        {
            get
            {
                if (CurrentCapturableContext() != null)
                {
                    return false;
                }

                TaskScheduler scheduler = TaskScheduler.InternalCurrent;
                return scheduler == null || scheduler == TaskScheduler.Default;
            }
        }

        // The current SynchronizationContext when an await returns to it: one of a derived type, since the base type
        // posts to the thread pool, where a continuation without a context runs anyway. The type test sits in its own
        // method so that the usual case without a context stays on IronIR, which does not translate ldtoken.
        internal static SynchronizationContext CurrentCapturableContext()
        {
            SynchronizationContext context = SynchronizationContext.Current;
            return context != null && IsDerivedContext(context) ? context : null;
        }

        private static bool IsDerivedContext(SynchronizationContext context)
        {
            return context.GetType() != typeof(SynchronizationContext);
        }

        // The continuation is not part of the completing task: it runs as no task, and its exception is not the completing
        // code's failure, so it surfaces where a scheduled continuation's would.
        private void RunInline()
        {
            Thread currentThread = Thread.CurrentThread;
            Task previousTask = currentThread._currentTask;
            currentThread._currentTask = null;
            try
            {
                Invoke();
            }
            catch (Exception exception)
            {
                Task.ThrowAsync(exception, null);
            }

            currentThread._currentTask = previousTask;
        }

        // The task that runs the continuation on its scheduler, under the captured ExecutionContext.
        private Task CreateSchedulerTask()
        {
            Task task = new Task(s_runOnScheduler, _continuation, null, default(CancellationToken), TaskCreationOptions.None, InternalTaskOptions.QueuedByRuntime, _scheduler);
            task.CapturedContext = _executionContext;
            return task;
        }

        private static void RunOnScheduler(object state)
        {
            try
            {
                ((Action)state)();
            }
            catch (Exception exception)
            {
                Task.ThrowAsync(exception, null);
            }
        }

        private void Post()
        {
            try
            {
                _context.Post(s_postCallback, this);
            }
            catch (Exception exception)
            {
                Task.ThrowAsync(exception, null);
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

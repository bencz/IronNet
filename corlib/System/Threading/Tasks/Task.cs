// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Threading/Tasks/Task.cs
// (adapted for IronNet: no event tracing, debugger support, WaitAsync, WhenEach, span or TimeProvider members; the
// current task is a field of Thread; a waiter blocks on a monitor the task pulses instead of a ManualResetEventSlim;
// an await continuation is an AsyncContinuation; exceptions are kept without ExceptionDispatchInfo, as the runtime
// records no stack traces to preserve).

using System.Collections.Generic;
using System.Runtime.CompilerServices;

namespace System.Threading.Tasks
{
    public class Task : IAsyncResult, IDisposable, IThreadPoolWorkItem
    {
        private static int s_taskIdCounter;

        private int m_taskId;
        internal Delegate m_action;
        private protected object m_stateObject;
        internal TaskScheduler m_taskScheduler;
        internal volatile int m_stateFlags;

        // m_stateFlags holds the TaskCreationOptions and InternalTaskOptions in OptionsMask and these state bits above it.
        [Flags]
        internal enum TaskStateFlags
        {
            Started = 0x10000,
            DelegateInvoked = 0x20000,
            Disposed = 0x40000,
            ExceptionObservedByParent = 0x80000,
            CancellationAcknowledged = 0x100000,
            Faulted = 0x200000,
            Canceled = 0x400000,
            WaitingOnChildren = 0x800000,
            RanToCompletion = 0x1000000,
            WaitingForActivation = 0x2000000,
            CompletionReserved = 0x4000000,
            ExecutionContextIsNull = 0x20000000,
            CompletedMask = Canceled | Faulted | RanToCompletion,
            OptionsMask = 0xFFFF,
        }

        // ContingentProperties.m_internalCancellationRequested once the task was asked to cancel.
        private const int CANCELLATION_REQUESTED = 0x1;

        // null, one continuation, a List<object> of them, or s_taskCompletionSentinel once the task completed. A
        // continuation is an AsyncContinuation (an await), a TaskContinuation (ContinueWith) or an ITaskCompletionAction.
        private volatile object m_continuationObject;
        private static readonly object s_taskCompletionSentinel = new object();

        // The monitor a waiter blocks on, created by the first one; completion pulses it.
        private volatile object m_waitGate;

        // The properties most tasks never need, created on first use.
        internal sealed class ContingentProperties
        {
            internal ExecutionContext m_capturedContext;
            internal volatile ManualResetEvent m_completionEvent;
            internal volatile TaskExceptionHolder m_exceptionsHolder;
            internal CancellationToken m_cancellationToken;
            internal CancellationTokenRegistration m_cancellationRegistration;
            internal volatile int m_internalCancellationRequested;
            internal volatile int m_completionCountdown = 1;
            internal volatile List<Task> m_exceptionalChildren;
            internal Task m_parent;

            internal void SetCompleted()
            {
                ManualResetEvent completionEvent = m_completionEvent;
                if (completionEvent != null)
                {
                    SetEvent(completionEvent);
                }
            }

            internal static void SetEvent(ManualResetEvent completionEvent)
            {
                try
                {
                    completionEvent.Set();
                }
                catch (ObjectDisposedException)
                {
                }
            }

            internal void UnregisterCancellationCallback()
            {
                CancellationTokenRegistration registration = m_cancellationRegistration;
                m_cancellationRegistration = default(CancellationTokenRegistration);
                registration.Dispose();
            }
        }

        internal volatile ContingentProperties m_contingentProperties;

        // A task completed when it is created: canceled with ct, or ran to completion.
        internal Task(bool canceled, TaskCreationOptions creationOptions, CancellationToken ct)
        {
            int optionFlags = (int)creationOptions;
            if (canceled)
            {
                m_stateFlags = (int)TaskStateFlags.Canceled | (int)TaskStateFlags.CancellationAcknowledged | optionFlags;
                ContingentProperties props = new ContingentProperties();
                props.m_cancellationToken = ct;
                props.m_internalCancellationRequested = CANCELLATION_REQUESTED;
                m_contingentProperties = props;
            }
            else
            {
                m_stateFlags = (int)TaskStateFlags.RanToCompletion | optionFlags;
            }
        }

        // A promise, completed through TrySetResult, TrySetException or TrySetCanceled.
        internal Task()
        {
            m_stateFlags = (int)TaskStateFlags.WaitingForActivation | (int)InternalTaskOptions.PromiseTask;
        }

        // A promise with the options of TaskCompletionSource: AttachedToParent and RunContinuationsAsynchronously.
        internal Task(object state, TaskCreationOptions creationOptions, bool promiseStyle)
        {
            if ((creationOptions & ~(TaskCreationOptions.AttachedToParent | TaskCreationOptions.RunContinuationsAsynchronously)) != 0)
            {
                throw new ArgumentOutOfRangeException(nameof(creationOptions));
            }

            if ((creationOptions & TaskCreationOptions.AttachedToParent) != 0)
            {
                Task parent = InternalCurrent;
                if (parent != null)
                {
                    EnsureContingentPropertiesInitializedUnsafe().m_parent = parent;
                }
            }

            TaskConstructorCore(null, state, default(CancellationToken), creationOptions, InternalTaskOptions.PromiseTask, null);
        }

        public Task(Action action)
            : this(action, null, null, default(CancellationToken), TaskCreationOptions.None, InternalTaskOptions.None, null)
        {
        }

        public Task(Action action, CancellationToken cancellationToken)
            : this(action, null, null, cancellationToken, TaskCreationOptions.None, InternalTaskOptions.None, null)
        {
        }

        public Task(Action action, TaskCreationOptions creationOptions)
            : this(action, null, InternalCurrentIfAttached(creationOptions), default(CancellationToken), creationOptions, InternalTaskOptions.None, null)
        {
        }

        public Task(Action action, CancellationToken cancellationToken, TaskCreationOptions creationOptions)
            : this(action, null, InternalCurrentIfAttached(creationOptions), cancellationToken, creationOptions, InternalTaskOptions.None, null)
        {
        }

        public Task(Action<object> action, object state)
            : this(action, state, null, default(CancellationToken), TaskCreationOptions.None, InternalTaskOptions.None, null)
        {
        }

        public Task(Action<object> action, object state, CancellationToken cancellationToken)
            : this(action, state, null, cancellationToken, TaskCreationOptions.None, InternalTaskOptions.None, null)
        {
        }

        public Task(Action<object> action, object state, TaskCreationOptions creationOptions)
            : this(action, state, InternalCurrentIfAttached(creationOptions), default(CancellationToken), creationOptions, InternalTaskOptions.None, null)
        {
        }

        public Task(Action<object> action, object state, CancellationToken cancellationToken, TaskCreationOptions creationOptions)
            : this(action, state, InternalCurrentIfAttached(creationOptions), cancellationToken, creationOptions, InternalTaskOptions.None, null)
        {
        }

        internal Task(Delegate action, object state, Task parent, CancellationToken cancellationToken,
            TaskCreationOptions creationOptions, InternalTaskOptions internalOptions, TaskScheduler scheduler)
        {
            if (action == null)
            {
                throw new ArgumentNullException(nameof(action));
            }

            if (parent != null && (creationOptions & TaskCreationOptions.AttachedToParent) != 0)
            {
                EnsureContingentPropertiesInitializedUnsafe().m_parent = parent;
            }

            TaskConstructorCore(action, state, cancellationToken, creationOptions, internalOptions, scheduler);
            CapturedContext = ExecutionContext.Capture();
        }

        internal void TaskConstructorCore(Delegate action, object state, CancellationToken cancellationToken,
            TaskCreationOptions creationOptions, InternalTaskOptions internalOptions, TaskScheduler scheduler)
        {
            m_action = action;
            m_stateObject = state;
            m_taskScheduler = scheduler;

            if ((creationOptions & ~(TaskCreationOptions.AttachedToParent | TaskCreationOptions.LongRunning | TaskCreationOptions.DenyChildAttach |
                                     TaskCreationOptions.HideScheduler | TaskCreationOptions.PreferFairness | TaskCreationOptions.RunContinuationsAsynchronously)) != 0)
            {
                throw new ArgumentOutOfRangeException(nameof(creationOptions));
            }

            int tmpFlags = (int)creationOptions | (int)internalOptions;
            m_stateFlags = m_action == null || (internalOptions & InternalTaskOptions.ContinuationTask) != 0
                ? tmpFlags | (int)TaskStateFlags.WaitingForActivation
                : tmpFlags;

            ContingentProperties props = m_contingentProperties;
            if (props != null)
            {
                Task parent = props.m_parent;
                if (parent != null && (creationOptions & TaskCreationOptions.AttachedToParent) != 0 && (parent.CreationOptions & TaskCreationOptions.DenyChildAttach) == 0)
                {
                    parent.AddNewChild();
                }
            }

            if (cancellationToken.CanBeCanceled)
            {
                AssignCancellationToken(cancellationToken, null, null);
            }
        }

        // Cancels the task when the token is canceled before the task runs; a continuation is also removed from its
        // antecedent then.
        private void AssignCancellationToken(CancellationToken cancellationToken, Task antecedent, TaskContinuation continuation)
        {
            ContingentProperties props = EnsureContingentPropertiesInitializedUnsafe();
            props.m_cancellationToken = cancellationToken;

            try
            {
                if (((InternalTaskOptions)Options & (InternalTaskOptions.QueuedByRuntime | InternalTaskOptions.PromiseTask | InternalTaskOptions.LazyCancellation)) == 0)
                {
                    if (cancellationToken.IsCancellationRequested)
                    {
                        InternalCancel();
                    }
                    else if (antecedent == null)
                    {
                        props.m_cancellationRegistration = cancellationToken.UnsafeRegister(s_cancelCallback, this);
                    }
                    else
                    {
                        props.m_cancellationRegistration = cancellationToken.UnsafeRegister(s_cancelContinuationCallback, new ContinuationCancellation(this, antecedent, continuation));
                    }
                }
            }
            catch
            {
                Task parent = m_contingentProperties?.m_parent;
                if (parent != null && (Options & TaskCreationOptions.AttachedToParent) != 0 && (parent.Options & TaskCreationOptions.DenyChildAttach) == 0)
                {
                    parent.DisregardChild();
                }

                throw;
            }
        }

        private static readonly Action<object> s_cancelCallback = state => ((Task)state).InternalCancel();

        private static readonly Action<object> s_cancelContinuationCallback = state =>
        {
            ContinuationCancellation cancellation = (ContinuationCancellation)state;
            cancellation.Antecedent.RemoveContinuation(cancellation.Continuation);
            cancellation.Target.InternalCancel();
        };

        private sealed class ContinuationCancellation
        {
            internal readonly Task Target;
            internal readonly Task Antecedent;
            internal readonly TaskContinuation Continuation;

            internal ContinuationCancellation(Task target, Task antecedent, TaskContinuation continuation)
            {
                Target = target;
                Antecedent = antecedent;
                Continuation = continuation;
            }
        }

        internal TaskCreationOptions Options => OptionsMethod(m_stateFlags);

        internal static TaskCreationOptions OptionsMethod(int flags)
        {
            return (TaskCreationOptions)(flags & (int)TaskStateFlags.OptionsMask);
        }

        // Sets newBits unless one of illegalBits is set; false then.
        internal bool AtomicStateUpdate(int newBits, int illegalBits)
        {
            int flags = m_stateFlags;
            while (true)
            {
                if ((flags & illegalBits) != 0)
                {
                    return false;
                }

                int oldFlags = Interlocked.CompareExchange(ref m_stateFlags, flags | newBits, flags);
                if (oldFlags == flags)
                {
                    return true;
                }

                flags = oldFlags;
            }
        }

        internal bool AtomicStateUpdate(int newBits, int illegalBits, ref int oldFlags)
        {
            int flags = oldFlags = m_stateFlags;
            while (true)
            {
                if ((flags & illegalBits) != 0)
                {
                    return false;
                }

                oldFlags = Interlocked.CompareExchange(ref m_stateFlags, flags | newBits, flags);
                if (oldFlags == flags)
                {
                    return true;
                }

                flags = oldFlags;
            }
        }

        internal bool MarkStarted()
        {
            return AtomicStateUpdate((int)TaskStateFlags.Started, (int)TaskStateFlags.Canceled | (int)TaskStateFlags.Started);
        }

        internal void AddNewChild()
        {
            ContingentProperties props = EnsureContingentPropertiesInitialized();
            if (props.m_completionCountdown == 1)
            {
                props.m_completionCountdown++;
            }
            else
            {
                Interlocked.Increment(ref props.m_completionCountdown);
            }
        }

        internal void DisregardChild()
        {
            ContingentProperties props = EnsureContingentPropertiesInitialized();
            Interlocked.Decrement(ref props.m_completionCountdown);
        }

        public void Start()
        {
            Start(TaskScheduler.Current);
        }

        public void Start(TaskScheduler scheduler)
        {
            int flags = m_stateFlags;
            if (IsCompletedMethod(flags))
            {
                throw new InvalidOperationException(SR.Task_Start_TaskCompleted);
            }
            if (scheduler == null)
            {
                throw new ArgumentNullException(nameof(scheduler));
            }

            TaskCreationOptions options = OptionsMethod(flags);
            if ((options & (TaskCreationOptions)InternalTaskOptions.PromiseTask) != 0)
            {
                throw new InvalidOperationException(SR.Task_Start_Promise);
            }
            if ((options & (TaskCreationOptions)InternalTaskOptions.ContinuationTask) != 0)
            {
                throw new InvalidOperationException(SR.Task_Start_ContinuationTask);
            }
            if (Interlocked.CompareExchange(ref m_taskScheduler, scheduler, null) != null)
            {
                throw new InvalidOperationException(SR.Task_Start_AlreadyStarted);
            }

            ScheduleAndStart(true);
        }

        public void RunSynchronously()
        {
            InternalRunSynchronously(TaskScheduler.Current, true);
        }

        public void RunSynchronously(TaskScheduler scheduler)
        {
            if (scheduler == null)
            {
                throw new ArgumentNullException(nameof(scheduler));
            }

            InternalRunSynchronously(scheduler, true);
        }

        internal void InternalRunSynchronously(TaskScheduler scheduler, bool waitForCompletion)
        {
            int flags = m_stateFlags;
            TaskCreationOptions options = OptionsMethod(flags);
            if ((options & (TaskCreationOptions)InternalTaskOptions.ContinuationTask) != 0)
            {
                throw new InvalidOperationException(SR.Task_RunSynchronously_Continuation);
            }
            if ((options & (TaskCreationOptions)InternalTaskOptions.PromiseTask) != 0)
            {
                throw new InvalidOperationException(SR.Task_RunSynchronously_Promise);
            }
            if (IsCompletedMethod(flags))
            {
                throw new InvalidOperationException(SR.Task_RunSynchronously_TaskCompleted);
            }
            if (Interlocked.CompareExchange(ref m_taskScheduler, scheduler, null) != null)
            {
                throw new InvalidOperationException(SR.Task_RunSynchronously_AlreadyStarted);
            }

            if (MarkStarted())
            {
                bool taskQueued = false;
                try
                {
                    if (!scheduler.TryRunInline(this, false))
                    {
                        scheduler.InternalQueueTask(this);
                        taskQueued = true;
                    }

                    if (waitForCompletion && !IsCompleted)
                    {
                        SpinThenBlockingWait(Timeout.Infinite, default(CancellationToken));
                    }
                }
                catch (Exception e)
                {
                    if (taskQueued)
                    {
                        throw;
                    }

                    // The scheduler failed to run or queue the task: it faults with the failure, which is thrown too.
                    TaskSchedulerException tse = new TaskSchedulerException(e);
                    AddException(tse);
                    Finish(false);
                    m_contingentProperties.m_exceptionsHolder.MarkAsHandled(false);
                    throw tse;
                }
            }
            else
            {
                throw new InvalidOperationException(SR.Task_RunSynchronously_TaskCompleted);
            }
        }

        internal static Task InternalStartNew(Task creatingTask, Delegate action, object state, CancellationToken cancellationToken, TaskScheduler scheduler,
            TaskCreationOptions options, InternalTaskOptions internalOptions)
        {
            if (scheduler == null)
            {
                throw new ArgumentNullException(nameof(scheduler));
            }

            Task t = new Task(action, state, creatingTask, cancellationToken, options, internalOptions | InternalTaskOptions.QueuedByRuntime, scheduler);
            t.ScheduleAndStart(false);
            return t;
        }

        // Task.Factory.StartNew(action, state, cancellationToken, TaskCreationOptions.DenyChildAttach, TaskScheduler.Default),
        // which the async members of the IO classes use.
        internal static Task StartOnPool(Action<object> action, object state, CancellationToken cancellationToken)
        {
            return InternalStartNew(null, action, state, cancellationToken, TaskScheduler.Default, TaskCreationOptions.DenyChildAttach, InternalTaskOptions.None);
        }

        internal static Task<TResult> StartOnPool<TResult>(Func<object, TResult> function, object state)
        {
            return Task<TResult>.StartNew(null, function, state, default(CancellationToken), TaskCreationOptions.DenyChildAttach, InternalTaskOptions.None, TaskScheduler.Default);
        }

        internal static int NewId()
        {
            int newId;
            do
            {
                newId = Interlocked.Increment(ref s_taskIdCounter);
            }
            while (newId == 0);

            return newId;
        }

        public int Id
        {
            get
            {
                if (m_taskId == 0)
                {
                    int newId = NewId();
                    Interlocked.CompareExchange(ref m_taskId, newId, 0);
                }

                return m_taskId;
            }
        }

        public static int? CurrentId
        {
            get
            {
                Task currentTask = InternalCurrent;
                if (currentTask != null)
                {
                    return currentTask.Id;
                }

                return null;
            }
        }

        internal static Task InternalCurrent => Thread.CurrentThread._currentTask;

        internal static Task InternalCurrentIfAttached(TaskCreationOptions creationOptions)
        {
            return (creationOptions & TaskCreationOptions.AttachedToParent) != 0 ? InternalCurrent : null;
        }

        public AggregateException Exception
        {
            get
            {
                AggregateException e = null;
                if (IsFaulted)
                {
                    e = GetExceptions(false);
                }

                return e;
            }
        }

        public TaskStatus Status
        {
            get
            {
                int sf = m_stateFlags;
                if ((sf & (int)TaskStateFlags.Faulted) != 0)
                {
                    return TaskStatus.Faulted;
                }
                if ((sf & (int)TaskStateFlags.Canceled) != 0)
                {
                    return TaskStatus.Canceled;
                }
                if ((sf & (int)TaskStateFlags.RanToCompletion) != 0)
                {
                    return TaskStatus.RanToCompletion;
                }
                if ((sf & (int)TaskStateFlags.WaitingOnChildren) != 0)
                {
                    return TaskStatus.WaitingForChildrenToComplete;
                }
                if ((sf & (int)TaskStateFlags.DelegateInvoked) != 0)
                {
                    return TaskStatus.Running;
                }
                if ((sf & (int)TaskStateFlags.Started) != 0)
                {
                    return TaskStatus.WaitingToRun;
                }
                if ((sf & (int)TaskStateFlags.WaitingForActivation) != 0)
                {
                    return TaskStatus.WaitingForActivation;
                }

                return TaskStatus.Created;
            }
        }

        public bool IsCanceled => (m_stateFlags & ((int)TaskStateFlags.Canceled | (int)TaskStateFlags.Faulted)) == (int)TaskStateFlags.Canceled;

        internal bool IsCancellationRequested
        {
            get
            {
                ContingentProperties props = m_contingentProperties;
                return props != null && (props.m_internalCancellationRequested == CANCELLATION_REQUESTED || props.m_cancellationToken.IsCancellationRequested);
            }
        }

        internal ContingentProperties EnsureContingentPropertiesInitialized()
        {
            ContingentProperties props = m_contingentProperties;
            if (props == null)
            {
                Interlocked.CompareExchange(ref m_contingentProperties, new ContingentProperties(), null);
                props = m_contingentProperties;
            }

            return props;
        }

        // For a task not yet visible to another thread.
        internal ContingentProperties EnsureContingentPropertiesInitializedUnsafe()
        {
            ContingentProperties props = m_contingentProperties;
            if (props == null)
            {
                props = new ContingentProperties();
                m_contingentProperties = props;
            }

            return props;
        }

        internal CancellationToken CancellationToken
        {
            get
            {
                ContingentProperties props = m_contingentProperties;
                return props == null ? default(CancellationToken) : props.m_cancellationToken;
            }
        }

        internal bool IsCancellationAcknowledged => (m_stateFlags & (int)TaskStateFlags.CancellationAcknowledged) != 0;

        public bool IsCompleted => IsCompletedMethod(m_stateFlags);

        private static bool IsCompletedMethod(int flags)
        {
            return (flags & (int)TaskStateFlags.CompletedMask) != 0;
        }

        public bool IsCompletedSuccessfully => (m_stateFlags & (int)TaskStateFlags.CompletedMask) == (int)TaskStateFlags.RanToCompletion;

        public TaskCreationOptions CreationOptions => Options & (TaskCreationOptions)(~InternalTaskOptions.InternalOptionsMask);

        WaitHandle IAsyncResult.AsyncWaitHandle
        {
            get
            {
                if ((m_stateFlags & (int)TaskStateFlags.Disposed) != 0)
                {
                    throw new ObjectDisposedException(null, SR.Task_ThrowIfDisposed);
                }

                return CompletedEvent;
            }
        }

        public object AsyncState => (m_stateFlags & (int)InternalTaskOptions.HiddenState) == 0 ? m_stateObject : null;

        bool IAsyncResult.CompletedSynchronously => false;

        internal TaskScheduler ExecutingTaskScheduler => m_taskScheduler;

        public static TaskFactory Factory { get; } = new TaskFactory();

        internal static readonly Task<VoidTaskResult> s_cachedCompleted = new Task<VoidTaskResult>(false, default(VoidTaskResult), (TaskCreationOptions)InternalTaskOptions.DoNotDispose, default(CancellationToken));

        public static Task CompletedTask => s_cachedCompleted;

        // The event of IAsyncResult.AsyncWaitHandle, created on first use and set on completion.
        internal ManualResetEvent CompletedEvent
        {
            get
            {
                ContingentProperties contingentProps = EnsureContingentPropertiesInitialized();
                if (contingentProps.m_completionEvent == null)
                {
                    bool wasCompleted = IsCompleted;
                    ManualResetEvent newEvent = new ManualResetEvent(wasCompleted);
                    if (Interlocked.CompareExchange(ref contingentProps.m_completionEvent, newEvent, null) != null)
                    {
                        newEvent.Dispose();
                    }
                    else if (!wasCompleted && IsCompleted)
                    {
                        ContingentProperties.SetEvent(newEvent);
                    }
                }

                return contingentProps.m_completionEvent;
            }
        }

        internal bool ExceptionRecorded
        {
            get
            {
                ContingentProperties props = m_contingentProperties;
                return props != null && props.m_exceptionsHolder != null && props.m_exceptionsHolder.ContainsFaultList;
            }
        }

        public bool IsFaulted => (m_stateFlags & (int)TaskStateFlags.Faulted) != 0;

        // The ExecutionContext the delegate runs under: null when its flow was suppressed, the Default instance when
        // nothing was set.
        internal ExecutionContext CapturedContext
        {
            get
            {
                if ((m_stateFlags & (int)TaskStateFlags.ExecutionContextIsNull) == (int)TaskStateFlags.ExecutionContextIsNull)
                {
                    return null;
                }

                return m_contingentProperties?.m_capturedContext ?? ExecutionContext.Default;
            }
            set
            {
                if (value == null)
                {
                    m_stateFlags |= (int)TaskStateFlags.ExecutionContextIsNull;
                }
                else if (value != ExecutionContext.Default)
                {
                    EnsureContingentPropertiesInitializedUnsafe().m_capturedContext = value;
                }
            }
        }

        public void Dispose()
        {
            Dispose(true);
            GC.SuppressFinalize(this);
        }

        protected virtual void Dispose(bool disposing)
        {
            if (disposing)
            {
                if ((Options & (TaskCreationOptions)InternalTaskOptions.DoNotDispose) != 0)
                {
                    return;
                }

                if (!IsCompleted)
                {
                    throw new InvalidOperationException(SR.Task_Dispose_NotCompleted);
                }

                ContingentProperties cp = m_contingentProperties;
                if (cp != null)
                {
                    ManualResetEvent completionEvent = cp.m_completionEvent;
                    if (completionEvent != null)
                    {
                        cp.m_completionEvent = null;
                        ContingentProperties.SetEvent(completionEvent);
                        completionEvent.Dispose();
                    }
                }
            }

            m_stateFlags |= (int)TaskStateFlags.Disposed;
        }

        internal void ScheduleAndStart(bool needsProtection)
        {
            if (needsProtection)
            {
                if (!MarkStarted())
                {
                    return;
                }
            }
            else
            {
                m_stateFlags |= (int)TaskStateFlags.Started;
            }

            try
            {
                m_taskScheduler.InternalQueueTask(this);
            }
            catch (Exception e)
            {
                // The task could not be queued: it faults with the failure, which the caller sees too.
                TaskSchedulerException tse = new TaskSchedulerException(e);
                AddException(tse);
                Finish(false);
                if ((Options & (TaskCreationOptions)InternalTaskOptions.ContinuationTask) == 0)
                {
                    m_contingentProperties.m_exceptionsHolder.MarkAsHandled(false);
                }

                throw tse;
            }
        }

        // exceptionObject is an Exception or an IEnumerable<Exception>; representsCancellation marks the
        // OperationCanceledException that canceled the task.
        internal void AddException(object exceptionObject)
        {
            AddException(exceptionObject, false);
        }

        internal void AddException(object exceptionObject, bool representsCancellation)
        {
            ContingentProperties props = EnsureContingentPropertiesInitialized();
            if (props.m_exceptionsHolder == null)
            {
                TaskExceptionHolder holder = new TaskExceptionHolder(this);
                if (Interlocked.CompareExchange(ref props.m_exceptionsHolder, holder, null) != null)
                {
                    holder.MarkAsHandled(false);
                }
            }

            lock (props)
            {
                props.m_exceptionsHolder.Add(exceptionObject, representsCancellation);
            }
        }

        private AggregateException GetExceptions(bool includeTaskCanceledExceptions)
        {
            Exception canceledException = null;
            if (includeTaskCanceledExceptions && IsCanceled)
            {
                canceledException = new TaskCanceledException(this);
            }

            if (ExceptionRecorded)
            {
                return m_contingentProperties.m_exceptionsHolder.CreateExceptionObject(false, canceledException);
            }
            if (canceledException != null)
            {
                return new AggregateException(canceledException);
            }

            return null;
        }

        // The exceptions of a faulted task, marked as observed (.NET's GetExceptionDispatchInfos).
        internal List<Exception> GetExceptionList()
        {
            return m_contingentProperties.m_exceptionsHolder.GetExceptions();
        }

        // The OperationCanceledException that canceled the task, or null (.NET's GetCancellationExceptionDispatchInfo).
        internal OperationCanceledException GetCancellationException()
        {
            return m_contingentProperties?.m_exceptionsHolder?.GetCancellationException();
        }

        internal void ThrowIfExceptional(bool includeTaskCanceledExceptions)
        {
            Exception exception = GetExceptions(includeTaskCanceledExceptions);
            if (exception != null)
            {
                UpdateExceptionObservedStatus();
                throw exception;
            }
        }

        // Throws exception where nothing can catch it: on targetContext, or on a thread-pool thread, which ends the
        // process as an unhandled exception.
        internal static void ThrowAsync(Exception exception, SynchronizationContext targetContext)
        {
            if (targetContext != null)
            {
                try
                {
                    targetContext.Post(state => throw (Exception)state, exception);
                    return;
                }
                catch (Exception postException)
                {
                    exception = new AggregateException(exception, postException);
                }
            }

            ThreadPool.QueueUserWorkItem(state => throw (Exception)state, exception);
        }

        // An attached child whose exception its parent observed does not fault the parent.
        internal void UpdateExceptionObservedStatus()
        {
            Task parent = m_contingentProperties?.m_parent;
            if (parent != null && (Options & TaskCreationOptions.AttachedToParent) != 0 && (parent.CreationOptions & TaskCreationOptions.DenyChildAttach) == 0 && InternalCurrent == parent)
            {
                m_stateFlags |= (int)TaskStateFlags.ExceptionObservedByParent;
            }
        }

        internal bool IsExceptionObservedByParent => (m_stateFlags & (int)TaskStateFlags.ExceptionObservedByParent) != 0;

        internal bool IsDelegateInvoked => (m_stateFlags & (int)TaskStateFlags.DelegateInvoked) != 0;

        // Completes the task once its delegate ran (userDelegateExecute) and its attached children completed.
        internal void Finish(bool userDelegateExecute)
        {
            if (m_contingentProperties == null)
            {
                FinishStageTwo();
            }
            else
            {
                FinishSlow(userDelegateExecute);
            }
        }

        private void FinishSlow(bool userDelegateExecute)
        {
            if (!userDelegateExecute)
            {
                FinishStageTwo();
            }
            else
            {
                ContingentProperties props = m_contingentProperties;
                if (props.m_completionCountdown == 1 || Interlocked.Decrement(ref props.m_completionCountdown) == 0)
                {
                    FinishStageTwo();
                }
                else
                {
                    AtomicStateUpdate((int)TaskStateFlags.WaitingOnChildren, (int)TaskStateFlags.Faulted | (int)TaskStateFlags.Canceled | (int)TaskStateFlags.RanToCompletion);
                }

                List<Task> exceptionalChildren = props.m_exceptionalChildren;
                if (exceptionalChildren != null)
                {
                    lock (exceptionalChildren)
                    {
                        exceptionalChildren.RemoveAll(s_isExceptionObservedByParentPredicate);
                    }
                }
            }
        }

        private static readonly Predicate<Task> s_isExceptionObservedByParentPredicate = t => t.IsExceptionObservedByParent;

        private void FinishStageTwo()
        {
            ContingentProperties cp = m_contingentProperties;
            if (cp != null)
            {
                AddExceptionsFromChildren(cp);
            }

            int completionState;
            if (ExceptionRecorded)
            {
                completionState = (int)TaskStateFlags.Faulted;
            }
            else if (IsCancellationRequested && IsCancellationAcknowledged)
            {
                completionState = (int)TaskStateFlags.Canceled;
            }
            else
            {
                completionState = (int)TaskStateFlags.RanToCompletion;
            }

            Interlocked.Exchange(ref m_stateFlags, m_stateFlags | completionState);

            cp = m_contingentProperties;
            if (cp != null)
            {
                cp.SetCompleted();
                cp.UnregisterCancellationCallback();
            }

            FinishStageThree();
        }

        internal void FinishStageThree()
        {
            m_action = null;
            ContingentProperties cp = m_contingentProperties;
            if (cp != null)
            {
                cp.m_capturedContext = null;
                NotifyParentIfPotentiallyAttachedTask();
            }

            FinishContinuations();
        }

        internal void NotifyParentIfPotentiallyAttachedTask()
        {
            Task parent = m_contingentProperties?.m_parent;
            if (parent != null && (parent.CreationOptions & TaskCreationOptions.DenyChildAttach) == 0 &&
                (((TaskCreationOptions)(m_stateFlags & (int)TaskStateFlags.OptionsMask)) & TaskCreationOptions.AttachedToParent) != 0)
            {
                parent.ProcessChildCompletion(this);
            }
        }

        internal void ProcessChildCompletion(Task childTask)
        {
            ContingentProperties props = m_contingentProperties;
            if (childTask.IsFaulted && !childTask.IsExceptionObservedByParent)
            {
                if (props.m_exceptionalChildren == null)
                {
                    Interlocked.CompareExchange(ref props.m_exceptionalChildren, new List<Task>(), null);
                }

                List<Task> exceptionalChildren = props.m_exceptionalChildren;
                if (exceptionalChildren != null)
                {
                    lock (exceptionalChildren)
                    {
                        exceptionalChildren.Add(childTask);
                    }
                }
            }

            if (Interlocked.Decrement(ref props.m_completionCountdown) == 0)
            {
                FinishStageTwo();
            }
        }

        internal void AddExceptionsFromChildren(ContingentProperties props)
        {
            List<Task> exceptionalChildren = props.m_exceptionalChildren;
            if (exceptionalChildren != null)
            {
                lock (exceptionalChildren)
                {
                    foreach (Task task in exceptionalChildren)
                    {
                        if (task.IsFaulted && !task.IsExceptionObservedByParent)
                        {
                            TaskExceptionHolder exceptionHolder = task.m_contingentProperties.m_exceptionsHolder;
                            AddException(exceptionHolder.CreateExceptionObject(false, null));
                        }
                    }
                }

                props.m_exceptionalChildren = null;
            }
        }

        // Runs the task unless it already ran or was canceled; false when another caller ran it (TaskScheduler.TryExecuteTask).
        internal bool ExecuteEntry()
        {
            int previousState = 0;
            if (!AtomicStateUpdate((int)TaskStateFlags.DelegateInvoked, (int)TaskStateFlags.DelegateInvoked | (int)TaskStateFlags.CompletedMask, ref previousState) &&
                (previousState & (int)TaskStateFlags.Canceled) == 0)
            {
                return false;
            }

            if (!IsCancellationRequested & !IsCanceled)
            {
                ExecuteWithThreadLocal();
            }
            else
            {
                ExecuteEntryCancellationRequestedOrCanceled();
            }

            return true;
        }

        // Run by a thread-pool worker once the default scheduler queued the task.
        void IThreadPoolWorkItem.Execute()
        {
            ExecuteEntryUnsafe();
        }

        // ExecuteEntry for a task that only its scheduler runs, so it cannot run twice.
        internal void ExecuteEntryUnsafe()
        {
            m_stateFlags |= (int)TaskStateFlags.DelegateInvoked;

            if (!IsCancellationRequested & !IsCanceled)
            {
                ExecuteWithThreadLocal();
            }
            else
            {
                ExecuteEntryCancellationRequestedOrCanceled();
            }
        }

        internal void ExecuteEntryCancellationRequestedOrCanceled()
        {
            if (!IsCanceled)
            {
                int prevState = Interlocked.Exchange(ref m_stateFlags, m_stateFlags | (int)TaskStateFlags.Canceled);
                if ((prevState & (int)TaskStateFlags.Canceled) == 0)
                {
                    CancellationCleanupLogic();
                }
            }
        }

        // The delegate runs as the thread's current task and under the captured context; the thread's contexts are back
        // before completion runs the continuations, and the current task after it, as in .NET. The contexts are
        // restored without .NET's try/finally while IronIR does not translate finally clauses (managed-corlib.md, async);
        // InnerInvoke's exceptions are caught, so only a failing completion leaves them changed.
        private void ExecuteWithThreadLocal()
        {
            Thread currentThread = Thread.CurrentThread;
            Task previousTask = currentThread._currentTask;
            ExecutionContext previousExecutionContext = currentThread._executionContext;
            SynchronizationContext previousSynchronizationContext = currentThread._synchronizationContext;
            currentThread._currentTask = this;

            ExecutionContext context = CapturedContext;
            if (context != null)
            {
                ExecutionContext.RestoreInternal(currentThread, context);
            }

            try
            {
                InnerInvoke();
            }
            catch (Exception exception)
            {
                HandleException(exception);
            }

            if (context != null)
            {
                ExecutionContext.RestoreContexts(currentThread, previousExecutionContext, previousSynchronizationContext);
            }

            Finish(true);
            currentThread._currentTask = previousTask;
        }

        internal virtual void InnerInvoke()
        {
            if (m_action is Action action)
            {
                action();
                return;
            }

            if (m_action is Action<object> actionWithState)
            {
                actionWithState(m_stateObject);
            }
        }

        // Only an OperationCanceledException for the task's own token, once it is canceled, cancels the task; any other
        // exception faults it.
        private void HandleException(Exception unhandledException)
        {
            if (unhandledException is OperationCanceledException exceptionAsOce && IsCancellationRequested &&
                m_contingentProperties.m_cancellationToken == exceptionAsOce.CancellationToken)
            {
                SetCancellationAcknowledged();
                AddException(exceptionAsOce, true);
            }
            else
            {
                AddException(unhandledException);
            }
        }

        public TaskAwaiter GetAwaiter()
        {
            return new TaskAwaiter(this);
        }

        public ConfiguredTaskAwaitable ConfigureAwait(bool continueOnCapturedContext)
        {
            return new ConfiguredTaskAwaitable(this, continueOnCapturedContext);
        }

        // .NET's SetContinuationForAwait: the continuation runs on the captured SynchronizationContext, else on the current
        // non-default TaskScheduler, else on the thread pool.
        internal void RegisterAwaitContinuation(Action continuation, bool continueOnCapturedContext, bool flowExecutionContext)
        {
            AsyncContinuation registration = new AsyncContinuation(continuation, continueOnCapturedContext, flowExecutionContext);
            if (!AddTaskContinuation(registration, false))
            {
                registration.Schedule();
            }
        }

        // .NET's TaskAwaiter.ValidateEnd: a task that ran to completion costs one test of its state.
        internal void GetResultForAwaiter()
        {
            if (IsCompletedSuccessfully)
            {
                return;
            }
            if (!IsCompleted)
            {
                InternalWait(Timeout.Infinite, default(CancellationToken));
            }
            if (!IsCompletedSuccessfully)
            {
                ThrowForAwait();
            }
        }

        // What awaiting a task that did not run to completion throws: its first exception, or the
        // OperationCanceledException that canceled it, or a TaskCanceledException (.NET's TaskAwaiter.ThrowForNonSuccess).
        internal void ThrowForAwait()
        {
            if (IsFaulted)
            {
                throw GetExceptionList()[0];
            }

            OperationCanceledException cancellation = GetCancellationException();
            if (cancellation != null)
            {
                throw cancellation;
            }

            throw new TaskCanceledException(this);
        }

        public static YieldAwaitable Yield()
        {
            return new YieldAwaitable();
        }

        public void Wait()
        {
            Wait(Timeout.Infinite, default(CancellationToken));
        }

        public bool Wait(TimeSpan timeout)
        {
            return Wait(timeout, default(CancellationToken));
        }

        // Public in .NET 5 and later, absent from .NET Standard 2.0.
        internal bool Wait(TimeSpan timeout, CancellationToken cancellationToken)
        {
            long totalMilliseconds = (long)timeout.TotalMilliseconds;
            if (totalMilliseconds < -1 || totalMilliseconds > int.MaxValue)
            {
                throw new ArgumentOutOfRangeException(nameof(timeout));
            }

            cancellationToken.ThrowIfCancellationRequested();
            return Wait((int)totalMilliseconds, cancellationToken);
        }

        public void Wait(CancellationToken cancellationToken)
        {
            Wait(Timeout.Infinite, cancellationToken);
        }

        public bool Wait(int millisecondsTimeout)
        {
            return Wait(millisecondsTimeout, default(CancellationToken));
        }

        public bool Wait(int millisecondsTimeout, CancellationToken cancellationToken)
        {
            if (millisecondsTimeout < -1)
            {
                throw new ArgumentOutOfRangeException(nameof(millisecondsTimeout));
            }

            if (IsCompletedSuccessfully)
            {
                return true;
            }

            if (!InternalWait(millisecondsTimeout, cancellationToken))
            {
                return false;
            }

            if (!IsCompletedSuccessfully)
            {
                if (IsCanceled)
                {
                    cancellationToken.ThrowIfCancellationRequested();
                }

                ThrowIfExceptional(true);
            }

            return true;
        }

        private bool WrappedTryRunInline()
        {
            if (m_taskScheduler == null)
            {
                return false;
            }

            try
            {
                return m_taskScheduler.TryRunInline(this, true);
            }
            catch (Exception e)
            {
                throw new TaskSchedulerException(e);
            }
        }

        // Runs the task here when its scheduler allows it before blocking (.NET's InternalWaitCore).
        internal bool InternalWait(int millisecondsTimeout, CancellationToken cancellationToken)
        {
            if (IsCompleted)
            {
                return true;
            }

            if (millisecondsTimeout == Timeout.Infinite && !cancellationToken.CanBeCanceled && WrappedTryRunInline() && IsCompleted)
            {
                return true;
            }

            return SpinThenBlockingWait(millisecondsTimeout, cancellationToken);
        }

        private object WaitGate
        {
            get
            {
                object gate = m_waitGate;
                if (gate == null)
                {
                    gate = new object();
                    object existing = Interlocked.CompareExchange(ref m_waitGate, gate, null);
                    if (existing != null)
                    {
                        gate = existing;
                    }
                }

                return gate;
            }
        }

        // Blocks until the task completes, the timeout elapses (false) or the token is canceled (an
        // OperationCanceledException). The waiter creates the gate before it reads the state, and completion publishes
        // the state before it reads the gate; both are full fences, so either the waiter sees the final state or
        // completion pulses the gate.
        private bool SpinThenBlockingWait(int millisecondsTimeout, CancellationToken cancellationToken)
        {
            if (IsCompleted)
            {
                return true;
            }

            int start = Environment.TickCount;
            CancellationTokenRegistration registration = cancellationToken.CanBeCanceled
                ? cancellationToken.UnsafeRegister(s_pulseWaiters, this)
                : default(CancellationTokenRegistration);

            try
            {
                object gate = WaitGate;
                Monitor.Enter(gate);
                try
                {
                    while (!IsCompleted)
                    {
                        cancellationToken.ThrowIfCancellationRequested();

                        int remaining = WaitHandle.RemainingTimeout(start, millisecondsTimeout);
                        if (remaining == 0 || !Monitor.Wait(gate, remaining))
                        {
                            return IsCompleted;
                        }
                    }

                    return true;
                }
                finally
                {
                    Monitor.Exit(gate);
                }
            }
            finally
            {
                registration.Dispose();
            }
        }

        // Waits for a completion another thread reserved (.NET spins; completion pulses the gate after it published the
        // final state, so blocking on it is equivalent).
        internal void SpinUntilCompleted()
        {
            SpinThenBlockingWait(Timeout.Infinite, default(CancellationToken));
        }

        private static readonly Action<object> s_pulseWaiters = state => ((Task)state).PulseWaiters();

        private void PulseWaiters()
        {
            object gate = m_waitGate;
            if (gate == null)
            {
                return;
            }

            Monitor.Enter(gate);
            try
            {
                Monitor.PulseAll(gate);
            }
            finally
            {
                Monitor.Exit(gate);
            }
        }

        // Cancels a task that has not started running: one that was not started, or that its scheduler gave back.
        internal void InternalCancel()
        {
            TaskSchedulerException tse = null;
            bool popped = false;

            if ((m_stateFlags & (int)TaskStateFlags.Started) != 0)
            {
                TaskScheduler ts = m_taskScheduler;
                try
                {
                    popped = ts != null && ts.TryDequeue(this);
                }
                catch (Exception e)
                {
                    tse = new TaskSchedulerException(e);
                }
            }

            RecordInternalCancellationRequest();

            bool mustCleanup = false;
            if (popped)
            {
                mustCleanup = AtomicStateUpdate((int)TaskStateFlags.Canceled, (int)TaskStateFlags.Canceled | (int)TaskStateFlags.DelegateInvoked);
            }
            else if ((m_stateFlags & (int)TaskStateFlags.Started) == 0)
            {
                mustCleanup = AtomicStateUpdate((int)TaskStateFlags.Canceled,
                    (int)TaskStateFlags.Canceled | (int)TaskStateFlags.Started | (int)TaskStateFlags.RanToCompletion | (int)TaskStateFlags.Faulted | (int)TaskStateFlags.DelegateInvoked);
            }

            if (mustCleanup)
            {
                CancellationCleanupLogic();
            }

            if (tse != null)
            {
                throw tse;
            }
        }

        // Cancels a continuation whose antecedent did not complete the way its options require; no other thread can
        // reach the continuation yet.
        internal void InternalCancelContinueWithInitialState()
        {
            m_stateFlags |= (int)TaskStateFlags.Canceled;
            CancellationCleanupLogic();
        }

        internal void RecordInternalCancellationRequest()
        {
            EnsureContingentPropertiesInitialized().m_internalCancellationRequested = CANCELLATION_REQUESTED;
        }

        internal void RecordInternalCancellationRequest(CancellationToken tokenToRecord, OperationCanceledException cancellationException)
        {
            RecordInternalCancellationRequest();

            if (tokenToRecord != default(CancellationToken))
            {
                m_contingentProperties.m_cancellationToken = tokenToRecord;
            }

            if (cancellationException != null)
            {
                AddException(cancellationException, true);
            }
        }

        internal void CancellationCleanupLogic()
        {
            Interlocked.Exchange(ref m_stateFlags, m_stateFlags | (int)TaskStateFlags.Canceled);

            ContingentProperties cp = m_contingentProperties;
            if (cp != null)
            {
                cp.SetCompleted();
                cp.UnregisterCancellationCallback();
            }

            FinishStageThree();
        }

        private void SetCancellationAcknowledged()
        {
            m_stateFlags |= (int)TaskStateFlags.CancellationAcknowledged;
        }

        internal bool TrySetResult()
        {
            if (AtomicStateUpdate((int)TaskStateFlags.CompletionReserved | (int)TaskStateFlags.RanToCompletion,
                (int)TaskStateFlags.CompletionReserved | (int)TaskStateFlags.RanToCompletion | (int)TaskStateFlags.Faulted | (int)TaskStateFlags.Canceled))
            {
                ContingentProperties props = m_contingentProperties;
                if (props != null)
                {
                    NotifyParentIfPotentiallyAttachedTask();
                    props.SetCompleted();
                }

                FinishContinuations();
                return true;
            }

            return false;
        }

        // exceptionObject is an Exception or an IEnumerable<Exception>.
        internal bool TrySetException(object exceptionObject)
        {
            EnsureContingentPropertiesInitialized();
            if (AtomicStateUpdate((int)TaskStateFlags.CompletionReserved,
                (int)TaskStateFlags.CompletionReserved | (int)TaskStateFlags.RanToCompletion | (int)TaskStateFlags.Faulted | (int)TaskStateFlags.Canceled))
            {
                AddException(exceptionObject);
                Finish(false);
                return true;
            }

            return false;
        }

        internal bool TrySetCanceled(CancellationToken tokenToRecord)
        {
            return TrySetCanceled(tokenToRecord, null);
        }

        // cancellationException is the OperationCanceledException that awaiting the task rethrows, or null.
        internal bool TrySetCanceled(CancellationToken tokenToRecord, OperationCanceledException cancellationException)
        {
            if (AtomicStateUpdate((int)TaskStateFlags.CompletionReserved,
                (int)TaskStateFlags.CompletionReserved | (int)TaskStateFlags.Canceled | (int)TaskStateFlags.Faulted | (int)TaskStateFlags.RanToCompletion))
            {
                RecordInternalCancellationRequest(tokenToRecord, cancellationException);
                CancellationCleanupLogic();
                return true;
            }

            return false;
        }

        // Wakes the waiters and runs the continuations; the final state is already published.
        internal void FinishContinuations()
        {
            PulseWaiters();

            object continuationObject = Interlocked.Exchange(ref m_continuationObject, s_taskCompletionSentinel);
            if (continuationObject != null)
            {
                RunContinuations(continuationObject);
            }
        }

        // The ContinueWith tasks without ExecuteSynchronously are queued first, and of the await continuations only the
        // first may run inline, the others are scheduled before it; then the rest run in order.
        private void RunContinuations(object continuationObject)
        {
            bool canInlineContinuations = (m_stateFlags & (int)TaskCreationOptions.RunContinuationsAsynchronously) == 0 && RuntimeHelpers.TryEnsureSufficientExecutionStack();

            List<object> list = continuationObject as List<object>;
            if (list == null)
            {
                RunContinuation(continuationObject, canInlineContinuations);
                return;
            }

            // Waits for an add or remove in progress; after it no add can succeed (AddTaskContinuationComplex checks the
            // sentinel).
            Monitor.Enter(list);
            Monitor.Exit(list);

            int count = list.Count;
            if (canInlineContinuations)
            {
                bool forceContinuationsAsync = false;
                for (int i = 0; i < count; i++)
                {
                    object currentContinuation = list[i];
                    if (currentContinuation == null)
                    {
                        continue;
                    }

                    if (currentContinuation is ContinueWithTaskContinuation stc)
                    {
                        if ((stc.m_options & TaskContinuationOptions.ExecuteSynchronously) == 0)
                        {
                            list[i] = null;
                            stc.Run(this, false);
                        }
                    }
                    else if (!(currentContinuation is ITaskCompletionAction))
                    {
                        if (forceContinuationsAsync)
                        {
                            list[i] = null;
                            RunContinuation(currentContinuation, false);
                        }

                        forceContinuationsAsync = true;
                    }
                }
            }

            for (int i = 0; i < count; i++)
            {
                object currentContinuation = list[i];
                if (currentContinuation != null)
                {
                    list[i] = null;
                    RunContinuation(currentContinuation, canInlineContinuations);
                }
            }
        }

        private void RunContinuation(object continuation, bool canInline)
        {
            if (continuation is AsyncContinuation awaitContinuation)
            {
                awaitContinuation.RunOrSchedule(canInline);
            }
            else if (continuation is TaskContinuation taskContinuation)
            {
                taskContinuation.Run(this, canInline);
            }
            else
            {
                ITaskCompletionAction completionAction = (ITaskCompletionAction)continuation;
                if (canInline || !completionAction.InvokeMayRunArbitraryCode)
                {
                    completionAction.Invoke(this);
                }
                else
                {
                    ThreadPool.UnsafeQueueUserWorkItemInternal(new CompletionActionInvoker(completionAction, this));
                }
            }
        }

        public Task ContinueWith(Action<Task> continuationAction)
        {
            return ContinueWith(continuationAction, TaskScheduler.Current, default(CancellationToken), TaskContinuationOptions.None);
        }

        public Task ContinueWith(Action<Task> continuationAction, CancellationToken cancellationToken)
        {
            return ContinueWith(continuationAction, TaskScheduler.Current, cancellationToken, TaskContinuationOptions.None);
        }

        public Task ContinueWith(Action<Task> continuationAction, TaskScheduler scheduler)
        {
            return ContinueWith(continuationAction, scheduler, default(CancellationToken), TaskContinuationOptions.None);
        }

        public Task ContinueWith(Action<Task> continuationAction, TaskContinuationOptions continuationOptions)
        {
            return ContinueWith(continuationAction, TaskScheduler.Current, default(CancellationToken), continuationOptions);
        }

        public Task ContinueWith(Action<Task> continuationAction, CancellationToken cancellationToken, TaskContinuationOptions continuationOptions, TaskScheduler scheduler)
        {
            return ContinueWith(continuationAction, scheduler, cancellationToken, continuationOptions);
        }

        internal Task ContinueWith(Action<Task> continuationAction, TaskScheduler scheduler, CancellationToken cancellationToken, TaskContinuationOptions continuationOptions)
        {
            if (continuationAction == null)
            {
                throw new ArgumentNullException(nameof(continuationAction));
            }
            if (scheduler == null)
            {
                throw new ArgumentNullException(nameof(scheduler));
            }

            CreationOptionsFromContinuationOptions(continuationOptions, out TaskCreationOptions creationOptions, out InternalTaskOptions internalOptions);
            Task continuationTask = new ContinuationTaskFromTask(this, continuationAction, null, creationOptions, internalOptions);
            ContinueWithCore(continuationTask, scheduler, cancellationToken, continuationOptions);
            return continuationTask;
        }

        public Task ContinueWith(Action<Task, object> continuationAction, object state)
        {
            return ContinueWith(continuationAction, state, TaskScheduler.Current, default(CancellationToken), TaskContinuationOptions.None);
        }

        public Task ContinueWith(Action<Task, object> continuationAction, object state, CancellationToken cancellationToken)
        {
            return ContinueWith(continuationAction, state, TaskScheduler.Current, cancellationToken, TaskContinuationOptions.None);
        }

        public Task ContinueWith(Action<Task, object> continuationAction, object state, TaskScheduler scheduler)
        {
            return ContinueWith(continuationAction, state, scheduler, default(CancellationToken), TaskContinuationOptions.None);
        }

        public Task ContinueWith(Action<Task, object> continuationAction, object state, TaskContinuationOptions continuationOptions)
        {
            return ContinueWith(continuationAction, state, TaskScheduler.Current, default(CancellationToken), continuationOptions);
        }

        public Task ContinueWith(Action<Task, object> continuationAction, object state, CancellationToken cancellationToken, TaskContinuationOptions continuationOptions, TaskScheduler scheduler)
        {
            return ContinueWith(continuationAction, state, scheduler, cancellationToken, continuationOptions);
        }

        internal Task ContinueWith(Action<Task, object> continuationAction, object state, TaskScheduler scheduler, CancellationToken cancellationToken, TaskContinuationOptions continuationOptions)
        {
            if (continuationAction == null)
            {
                throw new ArgumentNullException(nameof(continuationAction));
            }
            if (scheduler == null)
            {
                throw new ArgumentNullException(nameof(scheduler));
            }

            CreationOptionsFromContinuationOptions(continuationOptions, out TaskCreationOptions creationOptions, out InternalTaskOptions internalOptions);
            Task continuationTask = new ContinuationTaskFromTask(this, continuationAction, state, creationOptions, internalOptions);
            ContinueWithCore(continuationTask, scheduler, cancellationToken, continuationOptions);
            return continuationTask;
        }

        public Task<TResult> ContinueWith<TResult>(Func<Task, TResult> continuationFunction)
        {
            return ContinueWith(continuationFunction, TaskScheduler.Current, default(CancellationToken), TaskContinuationOptions.None);
        }

        public Task<TResult> ContinueWith<TResult>(Func<Task, TResult> continuationFunction, CancellationToken cancellationToken)
        {
            return ContinueWith(continuationFunction, TaskScheduler.Current, cancellationToken, TaskContinuationOptions.None);
        }

        public Task<TResult> ContinueWith<TResult>(Func<Task, TResult> continuationFunction, TaskScheduler scheduler)
        {
            return ContinueWith(continuationFunction, scheduler, default(CancellationToken), TaskContinuationOptions.None);
        }

        public Task<TResult> ContinueWith<TResult>(Func<Task, TResult> continuationFunction, TaskContinuationOptions continuationOptions)
        {
            return ContinueWith(continuationFunction, TaskScheduler.Current, default(CancellationToken), continuationOptions);
        }

        public Task<TResult> ContinueWith<TResult>(Func<Task, TResult> continuationFunction, CancellationToken cancellationToken, TaskContinuationOptions continuationOptions, TaskScheduler scheduler)
        {
            return ContinueWith(continuationFunction, scheduler, cancellationToken, continuationOptions);
        }

        internal Task<TResult> ContinueWith<TResult>(Func<Task, TResult> continuationFunction, TaskScheduler scheduler, CancellationToken cancellationToken, TaskContinuationOptions continuationOptions)
        {
            if (continuationFunction == null)
            {
                throw new ArgumentNullException(nameof(continuationFunction));
            }
            if (scheduler == null)
            {
                throw new ArgumentNullException(nameof(scheduler));
            }

            CreationOptionsFromContinuationOptions(continuationOptions, out TaskCreationOptions creationOptions, out InternalTaskOptions internalOptions);
            Task<TResult> continuationTask = new ContinuationResultTaskFromTask<TResult>(this, continuationFunction, null, creationOptions, internalOptions);
            ContinueWithCore(continuationTask, scheduler, cancellationToken, continuationOptions);
            return continuationTask;
        }

        public Task<TResult> ContinueWith<TResult>(Func<Task, object, TResult> continuationFunction, object state)
        {
            return ContinueWith(continuationFunction, state, TaskScheduler.Current, default(CancellationToken), TaskContinuationOptions.None);
        }

        public Task<TResult> ContinueWith<TResult>(Func<Task, object, TResult> continuationFunction, object state, CancellationToken cancellationToken)
        {
            return ContinueWith(continuationFunction, state, TaskScheduler.Current, cancellationToken, TaskContinuationOptions.None);
        }

        public Task<TResult> ContinueWith<TResult>(Func<Task, object, TResult> continuationFunction, object state, TaskScheduler scheduler)
        {
            return ContinueWith(continuationFunction, state, scheduler, default(CancellationToken), TaskContinuationOptions.None);
        }

        public Task<TResult> ContinueWith<TResult>(Func<Task, object, TResult> continuationFunction, object state, TaskContinuationOptions continuationOptions)
        {
            return ContinueWith(continuationFunction, state, TaskScheduler.Current, default(CancellationToken), continuationOptions);
        }

        public Task<TResult> ContinueWith<TResult>(Func<Task, object, TResult> continuationFunction, object state, CancellationToken cancellationToken, TaskContinuationOptions continuationOptions, TaskScheduler scheduler)
        {
            return ContinueWith(continuationFunction, state, scheduler, cancellationToken, continuationOptions);
        }

        internal Task<TResult> ContinueWith<TResult>(Func<Task, object, TResult> continuationFunction, object state, TaskScheduler scheduler, CancellationToken cancellationToken, TaskContinuationOptions continuationOptions)
        {
            if (continuationFunction == null)
            {
                throw new ArgumentNullException(nameof(continuationFunction));
            }
            if (scheduler == null)
            {
                throw new ArgumentNullException(nameof(scheduler));
            }

            CreationOptionsFromContinuationOptions(continuationOptions, out TaskCreationOptions creationOptions, out InternalTaskOptions internalOptions);
            Task<TResult> continuationTask = new ContinuationResultTaskFromTask<TResult>(this, continuationFunction, state, creationOptions, internalOptions);
            ContinueWithCore(continuationTask, scheduler, cancellationToken, continuationOptions);
            return continuationTask;
        }

        internal static void CreationOptionsFromContinuationOptions(TaskContinuationOptions continuationOptions, out TaskCreationOptions creationOptions, out InternalTaskOptions internalOptions)
        {
            const TaskContinuationOptions NotOnAnything = TaskContinuationOptions.NotOnCanceled | TaskContinuationOptions.NotOnFaulted | TaskContinuationOptions.NotOnRanToCompletion;
            const TaskContinuationOptions CreationOptionsMask = TaskContinuationOptions.PreferFairness | TaskContinuationOptions.LongRunning | TaskContinuationOptions.DenyChildAttach |
                TaskContinuationOptions.HideScheduler | TaskContinuationOptions.AttachedToParent | TaskContinuationOptions.RunContinuationsAsynchronously;
            const TaskContinuationOptions IllegalMask = TaskContinuationOptions.ExecuteSynchronously | TaskContinuationOptions.LongRunning;

            if ((continuationOptions & IllegalMask) == IllegalMask)
            {
                throw new ArgumentOutOfRangeException(nameof(continuationOptions), SR.Task_ContinueWith_ESandLR);
            }
            if ((continuationOptions & ~(CreationOptionsMask | NotOnAnything | TaskContinuationOptions.LazyCancellation | TaskContinuationOptions.ExecuteSynchronously)) != 0)
            {
                throw new ArgumentOutOfRangeException(nameof(continuationOptions));
            }
            if ((continuationOptions & NotOnAnything) == NotOnAnything)
            {
                throw new ArgumentOutOfRangeException(nameof(continuationOptions), SR.Task_ContinueWith_NotOnAnything);
            }

            creationOptions = (TaskCreationOptions)(continuationOptions & CreationOptionsMask);
            internalOptions = (continuationOptions & TaskContinuationOptions.LazyCancellation) != 0
                ? InternalTaskOptions.ContinuationTask | InternalTaskOptions.LazyCancellation
                : InternalTaskOptions.ContinuationTask;
        }

        internal void ContinueWithCore(Task continuationTask, TaskScheduler scheduler, CancellationToken cancellationToken, TaskContinuationOptions options)
        {
            ContinueWithTaskContinuation continuation = new ContinueWithTaskContinuation(continuationTask, options, scheduler);

            if (cancellationToken.CanBeCanceled)
            {
                if (IsCompleted || cancellationToken.IsCancellationRequested)
                {
                    continuationTask.AssignCancellationToken(cancellationToken, null, null);
                }
                else
                {
                    continuationTask.AssignCancellationToken(cancellationToken, this, continuation);
                }
            }

            if (!continuationTask.IsCompleted)
            {
                if (!AddTaskContinuation(continuation, false))
                {
                    continuation.Run(this, true);
                }
            }
        }

        // Adds an internal completion action, run when the task completes (at once when it already did).
        internal void AddCompletionAction(ITaskCompletionAction action, bool addBeforeOthers = false)
        {
            if (!AddTaskContinuation(action, addBeforeOthers))
            {
                action.Invoke(this);
            }
        }

        private bool AddTaskContinuationComplex(object tc, bool addBeforeOthers)
        {
            object oldValue = m_continuationObject;
            if (oldValue == s_taskCompletionSentinel)
            {
                return false;
            }

            List<object> list = oldValue as List<object>;
            if (list == null)
            {
                list = new List<object>();
                if (addBeforeOthers)
                {
                    list.Add(tc);
                    list.Add(oldValue);
                }
                else
                {
                    list.Add(oldValue);
                    list.Add(tc);
                }

                object expected = oldValue;
                oldValue = Interlocked.CompareExchange(ref m_continuationObject, list, expected);
                if (oldValue == expected)
                {
                    return true;
                }

                list = oldValue as List<object>;
                if (list == null)
                {
                    return false;
                }
            }

            lock (list)
            {
                if (m_continuationObject == s_taskCompletionSentinel)
                {
                    return false;
                }

                if (list.Count == list.Capacity)
                {
                    list.RemoveAll(s_isNullPredicate);
                }

                if (addBeforeOthers)
                {
                    list.Insert(0, tc);
                }
                else
                {
                    list.Add(tc);
                }
            }

            return true;
        }

        private static readonly Predicate<object> s_isNullPredicate = l => l == null;

        // Adds tc for completion to run; false when the task already completed.
        private bool AddTaskContinuation(object tc, bool addBeforeOthers)
        {
            if (IsCompleted)
            {
                return false;
            }

            if (m_continuationObject != null || Interlocked.CompareExchange(ref m_continuationObject, tc, null) != null)
            {
                return AddTaskContinuationComplex(tc, addBeforeOthers);
            }

            return true;
        }

        internal void RemoveContinuation(object continuationObject)
        {
            object continuationsLocalRef = m_continuationObject;
            if (continuationsLocalRef == s_taskCompletionSentinel)
            {
                return;
            }

            List<object> continuationsLocalListRef = continuationsLocalRef as List<object>;
            if (continuationsLocalListRef == null)
            {
                continuationsLocalRef = Interlocked.CompareExchange(ref m_continuationObject, new List<object>(), continuationObject);
                if (continuationsLocalRef != continuationObject)
                {
                    continuationsLocalListRef = continuationsLocalRef as List<object>;
                    if (continuationsLocalListRef == null)
                    {
                        return;
                    }
                }
                else
                {
                    return;
                }
            }

            lock (continuationsLocalListRef)
            {
                if (m_continuationObject == s_taskCompletionSentinel)
                {
                    return;
                }

                int index = continuationsLocalListRef.IndexOf(continuationObject);
                if (index >= 0)
                {
                    continuationsLocalListRef[index] = null;
                }
            }
        }

        public static void WaitAll(params Task[] tasks)
        {
            if (tasks == null)
            {
                throw new ArgumentNullException(nameof(tasks));
            }

            WaitAllCore(tasks, Timeout.Infinite, default(CancellationToken));
        }

        public static bool WaitAll(Task[] tasks, TimeSpan timeout)
        {
            long totalMilliseconds = (long)timeout.TotalMilliseconds;
            if (totalMilliseconds < -1 || totalMilliseconds > int.MaxValue)
            {
                throw new ArgumentOutOfRangeException(nameof(timeout));
            }
            if (tasks == null)
            {
                throw new ArgumentNullException(nameof(tasks));
            }

            return WaitAllCore(tasks, (int)totalMilliseconds, default(CancellationToken));
        }

        public static bool WaitAll(Task[] tasks, int millisecondsTimeout)
        {
            if (tasks == null)
            {
                throw new ArgumentNullException(nameof(tasks));
            }

            return WaitAllCore(tasks, millisecondsTimeout, default(CancellationToken));
        }

        public static void WaitAll(Task[] tasks, CancellationToken cancellationToken)
        {
            if (tasks == null)
            {
                throw new ArgumentNullException(nameof(tasks));
            }

            WaitAllCore(tasks, Timeout.Infinite, cancellationToken);
        }

        public static bool WaitAll(Task[] tasks, int millisecondsTimeout, CancellationToken cancellationToken)
        {
            if (tasks == null)
            {
                throw new ArgumentNullException(nameof(tasks));
            }

            return WaitAllCore(tasks, millisecondsTimeout, cancellationToken);
        }

        // The tasks are checked last to first, each incomplete one inlined when it can be; the others are waited for in
        // turn. Failures are reported once all completed: an OperationCanceledException when the token is canceled and no
        // task faulted, otherwise one AggregateException of every task's exceptions and a TaskCanceledException for each
        // canceled task.
        private static bool WaitAllCore(Task[] tasks, int millisecondsTimeout, CancellationToken cancellationToken)
        {
            if (millisecondsTimeout < -1)
            {
                throw new ArgumentOutOfRangeException(nameof(millisecondsTimeout));
            }

            cancellationToken.ThrowIfCancellationRequested();

            List<Task> waitedOnTaskList = null;
            bool exceptionSeen = false;
            bool cancellationSeen = false;
            bool returnValue = true;

            for (int i = tasks.Length - 1; i >= 0; i--)
            {
                Task task = tasks[i];
                if (task == null)
                {
                    throw new ArgumentException(SR.Task_WaitMulti_NullTask, nameof(tasks));
                }

                bool taskIsCompleted = task.IsCompleted;
                if (!taskIsCompleted)
                {
                    if (millisecondsTimeout != Timeout.Infinite || cancellationToken.CanBeCanceled)
                    {
                        AddToList(task, ref waitedOnTaskList, tasks.Length);
                    }
                    else
                    {
                        taskIsCompleted = task.WrappedTryRunInline() && task.IsCompleted;
                        if (!taskIsCompleted)
                        {
                            AddToList(task, ref waitedOnTaskList, tasks.Length);
                        }
                    }
                }

                if (taskIsCompleted)
                {
                    if (task.IsFaulted)
                    {
                        exceptionSeen = true;
                    }
                    else if (task.IsCanceled)
                    {
                        cancellationSeen = true;
                    }
                }
            }

            if (waitedOnTaskList != null)
            {
                int start = Environment.TickCount;
                for (int i = 0; i < waitedOnTaskList.Count && returnValue; i++)
                {
                    returnValue = waitedOnTaskList[i].SpinThenBlockingWait(WaitHandle.RemainingTimeout(start, millisecondsTimeout), cancellationToken);
                }

                if (returnValue)
                {
                    foreach (Task task in waitedOnTaskList)
                    {
                        if (task.IsFaulted)
                        {
                            exceptionSeen = true;
                        }
                        else if (task.IsCanceled)
                        {
                            cancellationSeen = true;
                        }
                    }
                }
            }

            if (returnValue && (exceptionSeen || cancellationSeen))
            {
                if (!exceptionSeen)
                {
                    cancellationToken.ThrowIfCancellationRequested();
                }

                List<Exception> exceptions = null;
                foreach (Task task in tasks)
                {
                    AddExceptionsForCompletedTask(ref exceptions, task);
                }

                throw new AggregateException(exceptions);
            }

            return returnValue;
        }

        private static void AddToList<T>(T item, ref List<T> list, int initSize)
        {
            if (list == null)
            {
                list = new List<T>(initSize);
            }

            list.Add(item);
        }

        internal static void AddExceptionsForCompletedTask(ref List<Exception> exceptions, Task t)
        {
            AggregateException ex = t.GetExceptions(true);
            if (ex != null)
            {
                // A parent that waits for an attached child observes the child's exceptions.
                t.UpdateExceptionObservedStatus();
                if (exceptions == null)
                {
                    exceptions = new List<Exception>(ex.InnerExceptions.Count);
                }

                exceptions.AddRange(ex.InnerExceptions);
            }
        }

        public static int WaitAny(params Task[] tasks)
        {
            return WaitAnyCore(tasks, Timeout.Infinite, default(CancellationToken));
        }

        public static int WaitAny(Task[] tasks, TimeSpan timeout)
        {
            long totalMilliseconds = (long)timeout.TotalMilliseconds;
            if (totalMilliseconds < -1 || totalMilliseconds > int.MaxValue)
            {
                throw new ArgumentOutOfRangeException(nameof(timeout));
            }

            return WaitAnyCore(tasks, (int)totalMilliseconds, default(CancellationToken));
        }

        public static int WaitAny(Task[] tasks, CancellationToken cancellationToken)
        {
            return WaitAnyCore(tasks, Timeout.Infinite, cancellationToken);
        }

        public static int WaitAny(Task[] tasks, int millisecondsTimeout)
        {
            return WaitAnyCore(tasks, millisecondsTimeout, default(CancellationToken));
        }

        public static int WaitAny(Task[] tasks, int millisecondsTimeout, CancellationToken cancellationToken)
        {
            return WaitAnyCore(tasks, millisecondsTimeout, cancellationToken);
        }

        private static int WaitAnyCore(Task[] tasks, int millisecondsTimeout, CancellationToken cancellationToken)
        {
            if (tasks == null)
            {
                throw new ArgumentNullException(nameof(tasks));
            }
            if (millisecondsTimeout < -1)
            {
                throw new ArgumentOutOfRangeException(nameof(millisecondsTimeout));
            }

            cancellationToken.ThrowIfCancellationRequested();

            int signaledTaskIndex = -1;
            for (int taskIndex = 0; taskIndex < tasks.Length; taskIndex++)
            {
                Task task = tasks[taskIndex];
                if (task == null)
                {
                    throw new ArgumentException(SR.Task_WaitMulti_NullTask, nameof(tasks));
                }

                if (signaledTaskIndex == -1 && task.IsCompleted)
                {
                    signaledTaskIndex = taskIndex;
                }
            }

            if (signaledTaskIndex == -1 && tasks.Length != 0)
            {
                Task<Task> firstCompleted = TaskFactory.CommonCWAnyLogic(tasks, true);
                bool waitCompleted = firstCompleted.Wait(millisecondsTimeout, cancellationToken);
                if (waitCompleted)
                {
                    signaledTaskIndex = Array.IndexOf(tasks, firstCompleted.Result);
                }
                else
                {
                    TaskFactory.CommonCWAnyLogicCleanup(firstCompleted);
                }
            }

            GC.KeepAlive(tasks);
            return signaledTaskIndex;
        }

        public static Task<TResult> FromResult<TResult>(TResult result)
        {
            return TaskCache<TResult>.FromResult(result);
        }

        public static Task FromException(Exception exception)
        {
            if (exception == null)
            {
                throw new ArgumentNullException(nameof(exception));
            }

            Task task = new Task();
            task.TrySetException(exception);
            return task;
        }

        public static Task<TResult> FromException<TResult>(Exception exception)
        {
            if (exception == null)
            {
                throw new ArgumentNullException(nameof(exception));
            }

            Task<TResult> task = new Task<TResult>();
            task.TrySetException(exception);
            return task;
        }

        public static Task FromCanceled(CancellationToken cancellationToken)
        {
            if (!cancellationToken.IsCancellationRequested)
            {
                throw new ArgumentOutOfRangeException(nameof(cancellationToken));
            }

            return new Task(true, TaskCreationOptions.None, cancellationToken);
        }

        public static Task<TResult> FromCanceled<TResult>(CancellationToken cancellationToken)
        {
            if (!cancellationToken.IsCancellationRequested)
            {
                throw new ArgumentOutOfRangeException(nameof(cancellationToken));
            }

            return new Task<TResult>(true, default(TResult), TaskCreationOptions.None, cancellationToken);
        }

        // A task canceled by exception, which awaiting it rethrows.
        internal static Task FromCanceled(OperationCanceledException exception)
        {
            Task task = new Task();
            task.TrySetCanceled(exception.CancellationToken, exception);
            return task;
        }

        internal static Task<TResult> FromCanceled<TResult>(OperationCanceledException exception)
        {
            Task<TResult> task = new Task<TResult>();
            task.TrySetCanceled(exception.CancellationToken, exception);
            return task;
        }

        public static Task Run(Action action)
        {
            return InternalStartNew(null, action, null, default(CancellationToken), TaskScheduler.Default, TaskCreationOptions.DenyChildAttach, InternalTaskOptions.None);
        }

        public static Task Run(Action action, CancellationToken cancellationToken)
        {
            return InternalStartNew(null, action, null, cancellationToken, TaskScheduler.Default, TaskCreationOptions.DenyChildAttach, InternalTaskOptions.None);
        }

        public static Task<TResult> Run<TResult>(Func<TResult> function)
        {
            return Task<TResult>.StartNew(null, function, default(CancellationToken), TaskCreationOptions.DenyChildAttach, InternalTaskOptions.None, TaskScheduler.Default);
        }

        public static Task<TResult> Run<TResult>(Func<TResult> function, CancellationToken cancellationToken)
        {
            return Task<TResult>.StartNew(null, function, cancellationToken, TaskCreationOptions.DenyChildAttach, InternalTaskOptions.None, TaskScheduler.Default);
        }

        public static Task Run(Func<Task> function)
        {
            return Run(function, default(CancellationToken));
        }

        // The outer task's failure, or the inner task's outcome, becomes the returned task's; an
        // OperationCanceledException thrown by the function cancels it (lookForOce).
        public static Task Run(Func<Task> function, CancellationToken cancellationToken)
        {
            if (function == null)
            {
                throw new ArgumentNullException(nameof(function));
            }
            if (cancellationToken.IsCancellationRequested)
            {
                return FromCanceled(cancellationToken);
            }

            Task<Task> task1 = Task<Task>.Factory.StartNew(function, cancellationToken, TaskCreationOptions.DenyChildAttach, TaskScheduler.Default);
            return new UnwrapPromise<VoidTaskResult>(task1, true);
        }

        public static Task<TResult> Run<TResult>(Func<Task<TResult>> function)
        {
            return Run(function, default(CancellationToken));
        }

        public static Task<TResult> Run<TResult>(Func<Task<TResult>> function, CancellationToken cancellationToken)
        {
            if (function == null)
            {
                throw new ArgumentNullException(nameof(function));
            }
            if (cancellationToken.IsCancellationRequested)
            {
                return FromCanceled<TResult>(cancellationToken);
            }

            Task<Task<TResult>> task1 = Task<Task<TResult>>.Factory.StartNew(function, cancellationToken, TaskCreationOptions.DenyChildAttach, TaskScheduler.Default);
            return new UnwrapPromise<TResult>(task1, true);
        }

        public static Task Delay(TimeSpan delay)
        {
            return Delay(delay, default(CancellationToken));
        }

        public static Task Delay(TimeSpan delay, CancellationToken cancellationToken)
        {
            return Delay(ValidateTimeout(delay, nameof(delay)), cancellationToken);
        }

        public static Task Delay(int millisecondsDelay)
        {
            return Delay(millisecondsDelay, default(CancellationToken));
        }

        public static Task Delay(int millisecondsDelay, CancellationToken cancellationToken)
        {
            if (millisecondsDelay < -1)
            {
                throw new ArgumentOutOfRangeException(nameof(millisecondsDelay), SR.Task_Delay_InvalidMillisecondsDelay);
            }

            return Delay((uint)millisecondsDelay, cancellationToken);
        }

        // Timeout.UnsignedInfinite waits until the token is canceled.
        internal static Task Delay(uint millisecondsDelay, CancellationToken cancellationToken)
        {
            if (cancellationToken.IsCancellationRequested)
            {
                return FromCanceled(cancellationToken);
            }
            if (millisecondsDelay == 0)
            {
                return CompletedTask;
            }

            return cancellationToken.CanBeCanceled
                ? new DelayPromiseWithCancellation(millisecondsDelay, cancellationToken)
                : new DelayPromise(millisecondsDelay);
        }

        internal static uint ValidateTimeout(TimeSpan timeout, string argument)
        {
            long totalMilliseconds = (long)timeout.TotalMilliseconds;
            if (totalMilliseconds < -1 || totalMilliseconds > Timer.MaxSupportedTimeout)
            {
                throw new ArgumentOutOfRangeException(argument, SR.Task_InvalidTimerTimeSpan);
            }

            return (uint)totalMilliseconds;
        }

        // The task of Task.Delay, completed by a timer of the timer queue.
        private class DelayPromise : Task
        {
            private static readonly TimerCallback s_timerCallback = state => ((DelayPromise)state).CompleteTimedOut();
            private readonly TimerQueueTimer _timer;

            internal DelayPromise(uint millisecondsDelay)
            {
                if (millisecondsDelay != Timeout.UnsignedInfinite)
                {
                    TimerQueueTimer timer = new TimerQueueTimer(s_timerCallback, this);
                    _timer = timer;
                    timer.Change(millisecondsDelay, Timeout.UnsignedInfinite);
                }
            }

            private void CompleteTimedOut()
            {
                if (TrySetResult())
                {
                    Cleanup();
                }
            }

            protected virtual void Cleanup()
            {
                _timer?.Dispose();
            }
        }

        // A delay canceled by a token. Its continuations then run asynchronously, so that they do not run inside the
        // Cancel call; a timer firing on its own thread runs them inline.
        private sealed class DelayPromiseWithCancellation : DelayPromise
        {
            private readonly CancellationTokenRegistration _registration;
            private readonly CancellationToken _token;

            internal DelayPromiseWithCancellation(uint millisecondsDelay, CancellationToken token) : base(millisecondsDelay)
            {
                _token = token;
                _registration = token.UnsafeRegister(s_delayCanceledCallback, this);
                if (IsCompleted)
                {
                    _registration.Dispose();
                }
            }

            private static readonly Action<object> s_delayCanceledCallback = state =>
            {
                DelayPromiseWithCancellation thisRef = (DelayPromiseWithCancellation)state;
                thisRef.AtomicStateUpdate((int)TaskCreationOptions.RunContinuationsAsynchronously, 0);
                if (thisRef.TrySetCanceled(thisRef._token))
                {
                    thisRef.Cleanup();
                }
            };

            protected override void Cleanup()
            {
                _registration.Dispose();
                base.Cleanup();
            }
        }

        public static Task WhenAll(IEnumerable<Task> tasks)
        {
            if (tasks == null)
            {
                throw new ArgumentNullException(nameof(tasks));
            }

            if (tasks is Task[] taskArray)
            {
                return WhenAllCore(taskArray, taskArray.Length);
            }

            List<Task> taskList = tasks as List<Task> ?? new List<Task>(tasks);
            return WhenAllCore(taskList, taskList.Count);
        }

        public static Task WhenAll(params Task[] tasks)
        {
            if (tasks == null)
            {
                throw new ArgumentNullException(nameof(tasks));
            }

            return WhenAllCore(tasks, tasks.Length);
        }

        private static Task WhenAllCore(IList<Task> tasks, int count)
        {
            switch (count)
            {
                case 0:
                    return CompletedTask;
                case 1:
                    Task t = tasks[0];
                    if (t == null)
                    {
                        throw new ArgumentException(SR.Task_MultiTaskContinuation_NullTask, nameof(tasks));
                    }

                    return t;
                default:
                    return new WhenAllPromise(tasks, count);
            }
        }

        // The task of WhenAll: completes when its count of tasks did. m_stateObject keeps the first failed or canceled
        // task, then a list of them, in completion order.
        private sealed class WhenAllPromise : Task, ITaskCompletionAction
        {
            private int _remainingToComplete;

            internal WhenAllPromise(IList<Task> tasks, int count)
            {
                m_stateFlags |= (int)InternalTaskOptions.HiddenState;

                for (int i = 0; i < count; i++)
                {
                    if (tasks[i] == null)
                    {
                        throw new ArgumentException(SR.Task_MultiTaskContinuation_NullTask, nameof(tasks));
                    }
                }

                _remainingToComplete = count;
                for (int i = 0; i < count; i++)
                {
                    Task task = tasks[i];
                    if (task == null || task.IsCompleted)
                    {
                        Invoke(task);
                    }
                    else
                    {
                        task.AddCompletionAction(this);
                    }
                }
            }

            public void Invoke(Task completedTask)
            {
                if (completedTask != null && !completedTask.IsCompletedSuccessfully)
                {
                    object failedOrCanceled = Interlocked.CompareExchange(ref m_stateObject, completedTask, null);
                    if (failedOrCanceled != null)
                    {
                        while (true)
                        {
                            if (failedOrCanceled is List<Task> list)
                            {
                                lock (list)
                                {
                                    list.Add(completedTask);
                                }

                                break;
                            }

                            Task first = (Task)failedOrCanceled;
                            List<Task> newList = new List<Task>();
                            newList.Add(first);
                            newList.Add(completedTask);
                            failedOrCanceled = Interlocked.CompareExchange(ref m_stateObject, newList, first);
                            if (failedOrCanceled == first)
                            {
                                break;
                            }
                        }
                    }
                }

                if (Interlocked.Decrement(ref _remainingToComplete) == 0)
                {
                    object failedOrCanceled = m_stateObject;
                    if (failedOrCanceled == null)
                    {
                        TrySetResult();
                    }
                    else
                    {
                        List<Exception> observedExceptions = null;
                        Task canceledTask = null;
                        if (failedOrCanceled is List<Task> list)
                        {
                            foreach (Task task in list)
                            {
                                HandleTask(task, ref observedExceptions, ref canceledTask);
                            }
                        }
                        else
                        {
                            HandleTask((Task)failedOrCanceled, ref observedExceptions, ref canceledTask);
                        }

                        if (observedExceptions != null)
                        {
                            TrySetException(observedExceptions);
                        }
                        else if (canceledTask != null)
                        {
                            TrySetCanceled(canceledTask.CancellationToken, canceledTask.GetCancellationException());
                        }
                    }
                }
            }

            // Any fault faults the result; without one, the first canceled task cancels it.
            private static void HandleTask(Task task, ref List<Exception> observedExceptions, ref Task canceledTask)
            {
                if (task.IsFaulted)
                {
                    if (observedExceptions == null)
                    {
                        observedExceptions = new List<Exception>();
                    }

                    observedExceptions.AddRange(task.GetExceptionList());
                }
                else if (task.IsCanceled)
                {
                    if (canceledTask == null)
                    {
                        canceledTask = task;
                    }
                }
            }

            public bool InvokeMayRunArbitraryCode => true;
        }

        public static Task<TResult[]> WhenAll<TResult>(IEnumerable<Task<TResult>> tasks)
        {
            if (tasks is Task<TResult>[] taskArray)
            {
                return WhenAll(taskArray);
            }

            if (tasks is ICollection<Task<TResult>> taskCollection)
            {
                int count = taskCollection.Count;
                if (count == 0)
                {
                    return new Task<TResult[]>(false, Array.Empty<TResult>(), TaskCreationOptions.None, default(CancellationToken));
                }

                taskArray = new Task<TResult>[count];
                taskCollection.CopyTo(taskArray, 0);
                foreach (Task<TResult> task in taskArray)
                {
                    if (task == null)
                    {
                        throw new ArgumentException(SR.Task_MultiTaskContinuation_NullTask, nameof(tasks));
                    }
                }

                return new WhenAllPromise<TResult>(taskArray);
            }

            if (tasks == null)
            {
                throw new ArgumentNullException(nameof(tasks));
            }

            List<Task<TResult>> taskList = new List<Task<TResult>>();
            foreach (Task<TResult> task in tasks)
            {
                if (task == null)
                {
                    throw new ArgumentException(SR.Task_MultiTaskContinuation_NullTask, nameof(tasks));
                }

                taskList.Add(task);
            }

            return taskList.Count == 0
                ? new Task<TResult[]>(false, Array.Empty<TResult>(), TaskCreationOptions.None, default(CancellationToken))
                : new WhenAllPromise<TResult>(taskList.ToArray());
        }

        public static Task<TResult[]> WhenAll<TResult>(params Task<TResult>[] tasks)
        {
            if (tasks == null)
            {
                throw new ArgumentNullException(nameof(tasks));
            }
            if (tasks.Length == 0)
            {
                return new Task<TResult[]>(false, Array.Empty<TResult>(), TaskCreationOptions.None, default(CancellationToken));
            }

            Task<TResult>[] tasksCopy = (Task<TResult>[])tasks.Clone();
            foreach (Task<TResult> task in tasksCopy)
            {
                if (task == null)
                {
                    throw new ArgumentException(SR.Task_MultiTaskContinuation_NullTask, nameof(tasks));
                }
            }

            return new WhenAllPromise<TResult>(tasksCopy);
        }

        // The task of WhenAll<TResult>: the results in task order, the exceptions in task order too.
        private sealed class WhenAllPromise<T> : Task<T[]>, ITaskCompletionAction
        {
            private readonly Task<T>[] m_tasks;
            private int m_count;

            internal WhenAllPromise(Task<T>[] tasks)
            {
                m_tasks = tasks;
                m_count = tasks.Length;

                foreach (Task<T> task in tasks)
                {
                    if (task.IsCompleted)
                    {
                        Invoke(task);
                    }
                    else
                    {
                        task.AddCompletionAction(this);
                    }
                }
            }

            public void Invoke(Task ignored)
            {
                if (Interlocked.Decrement(ref m_count) == 0)
                {
                    T[] results = new T[m_tasks.Length];
                    List<Exception> observedExceptions = null;
                    Task canceledTask = null;

                    for (int i = 0; i < m_tasks.Length; i++)
                    {
                        Task<T> task = m_tasks[i];
                        if (task.IsFaulted)
                        {
                            if (observedExceptions == null)
                            {
                                observedExceptions = new List<Exception>();
                            }

                            observedExceptions.AddRange(task.GetExceptionList());
                        }
                        else if (task.IsCanceled)
                        {
                            if (canceledTask == null)
                            {
                                canceledTask = task;
                            }
                        }
                        else
                        {
                            results[i] = task.ResultOnSuccess;
                        }

                        m_tasks[i] = null;
                    }

                    if (observedExceptions != null)
                    {
                        TrySetException(observedExceptions);
                    }
                    else if (canceledTask != null)
                    {
                        TrySetCanceled(canceledTask.CancellationToken, canceledTask.GetCancellationException());
                    }
                    else
                    {
                        TrySetResult(results);
                    }
                }
            }

            public bool InvokeMayRunArbitraryCode => true;
        }

        public static Task<Task> WhenAny(params Task[] tasks)
        {
            if (tasks == null)
            {
                throw new ArgumentNullException(nameof(tasks));
            }

            return WhenAnyCore(tasks);
        }

        private static Task<TTask> WhenAnyCore<TTask>(TTask[] tasks) where TTask : Task
        {
            if (tasks.Length == 2)
            {
                return WhenAny(tasks[0], tasks[1]);
            }
            if (tasks.Length == 0)
            {
                throw new ArgumentException(SR.Task_MultiTaskContinuation_EmptyTaskList, nameof(tasks));
            }

            TTask[] tasksCopy = (TTask[])tasks.Clone();
            foreach (TTask task in tasksCopy)
            {
                if (task == null)
                {
                    throw new ArgumentException(SR.Task_MultiTaskContinuation_NullTask, nameof(tasks));
                }
            }

            return TaskFactory.CommonCWAnyLogic(tasksCopy);
        }

        // Public in .NET 6 and later, absent from .NET Standard 2.0; WhenAny of two tasks runs here.
        private static Task<TTask> WhenAny<TTask>(TTask task1, TTask task2) where TTask : Task
        {
            if (task1 == null)
            {
                throw new ArgumentNullException(nameof(task1));
            }
            if (task2 == null)
            {
                throw new ArgumentNullException(nameof(task2));
            }

            return task1.IsCompleted ? FromResult(task1) :
                task2.IsCompleted ? FromResult(task2) :
                new TwoTaskWhenAnyPromise<TTask>(task1, task2);
        }

        private sealed class TwoTaskWhenAnyPromise<TTask> : Task<TTask>, ITaskCompletionAction where TTask : Task
        {
            private TTask _task1;
            private TTask _task2;

            public TwoTaskWhenAnyPromise(TTask task1, TTask task2)
            {
                _task1 = task1;
                _task2 = task2;

                task1.AddCompletionAction(this);
                task2.AddCompletionAction(this);
                if (task1.IsCompleted)
                {
                    task2.RemoveContinuation(this);
                }
            }

            public void Invoke(Task completingTask)
            {
                Task task1 = Interlocked.Exchange(ref _task1, null);
                if (task1 != null)
                {
                    Task task2 = _task2;
                    _task2 = null;

                    if (!task1.IsCompleted)
                    {
                        task1.RemoveContinuation(this);
                    }
                    else
                    {
                        task2.RemoveContinuation(this);
                    }

                    TrySetResult((TTask)completingTask);
                }
            }

            public bool InvokeMayRunArbitraryCode => true;
        }

        public static Task<Task> WhenAny(IEnumerable<Task> tasks)
        {
            return WhenAny<Task>(tasks);
        }

        private static Task<TTask> WhenAny<TTask>(IEnumerable<TTask> tasks) where TTask : Task
        {
            if (tasks is TTask[] tasksAsArray)
            {
                return WhenAnyCore(tasksAsArray);
            }

            if (tasks is ICollection<TTask> tasksAsCollection)
            {
                int count = tasksAsCollection.Count;
                if (count <= 0)
                {
                    throw new ArgumentException(SR.Task_MultiTaskContinuation_EmptyTaskList, nameof(tasks));
                }

                TTask[] taskArray = new TTask[count];
                tasksAsCollection.CopyTo(taskArray, 0);
                if (tasks.GetType() == typeof(List<TTask>))
                {
                    return WhenAnyCore(taskArray);
                }

                foreach (TTask task in taskArray)
                {
                    if (task == null)
                    {
                        throw new ArgumentException(SR.Task_MultiTaskContinuation_NullTask, nameof(tasks));
                    }
                }

                return TaskFactory.CommonCWAnyLogic(taskArray);
            }

            if (tasks == null)
            {
                throw new ArgumentNullException(nameof(tasks));
            }

            List<TTask> taskList = new List<TTask>();
            foreach (TTask task in tasks)
            {
                if (task == null)
                {
                    throw new ArgumentException(SR.Task_MultiTaskContinuation_NullTask, nameof(tasks));
                }

                taskList.Add(task);
            }

            if (taskList.Count == 0)
            {
                throw new ArgumentException(SR.Task_MultiTaskContinuation_EmptyTaskList, nameof(tasks));
            }

            return TaskFactory.CommonCWAnyLogic(taskList);
        }

        public static Task<Task<TResult>> WhenAny<TResult>(params Task<TResult>[] tasks)
        {
            if (tasks == null)
            {
                throw new ArgumentNullException(nameof(tasks));
            }

            return WhenAnyCore(tasks);
        }

        public static Task<Task<TResult>> WhenAny<TResult>(IEnumerable<Task<TResult>> tasks)
        {
            return WhenAny<Task<TResult>>(tasks);
        }
    }

    // A completion action of the runtime's own: WhenAll, WhenAny, Unwrap, ContinueWhenAll and ContinueWhenAny. It runs
    // inline when the task completes unless the task's continuations must run asynchronously and it may run arbitrary
    // code.
    internal interface ITaskCompletionAction
    {
        void Invoke(Task completingTask);

        bool InvokeMayRunArbitraryCode { get; }
    }

    internal sealed class CompletionActionInvoker : IThreadPoolWorkItem
    {
        private readonly ITaskCompletionAction m_action;
        private readonly Task m_completingTask;

        internal CompletionActionInvoker(ITaskCompletionAction action, Task completingTask)
        {
            m_action = action;
            m_completingTask = completingTask;
        }

        void IThreadPoolWorkItem.Execute()
        {
            m_action.Invoke(m_completingTask);
        }
    }

    // The task of Unwrap and of Run(Func<Task>): the outer task's failure, or the inner task's outcome, becomes its own.
    internal sealed class UnwrapPromise<TResult> : Task<TResult>, ITaskCompletionAction
    {
        private const byte STATE_WAITING_ON_OUTER_TASK = 0;
        private const byte STATE_WAITING_ON_INNER_TASK = 1;
        private const byte STATE_DONE = 2;

        private byte _state;
        private readonly bool _lookForOce;

        public UnwrapPromise(Task outerTask, bool lookForOce)
            : base((object)null, outerTask.CreationOptions & TaskCreationOptions.AttachedToParent)
        {
            _lookForOce = lookForOce;

            if (outerTask.IsCompleted)
            {
                ProcessCompletedOuterTask(outerTask);
            }
            else
            {
                outerTask.AddCompletionAction(this);
            }
        }

        public void Invoke(Task completingTask)
        {
            if (RuntimeHelpers.TryEnsureSufficientExecutionStack())
            {
                InvokeCore(completingTask);
            }
            else
            {
                ThreadPool.UnsafeQueueUserWorkItemInternal(new CompletionActionInvoker(new InvokeCoreAction(this), completingTask));
            }
        }

        private void InvokeCore(Task completingTask)
        {
            switch (_state)
            {
                case STATE_WAITING_ON_OUTER_TASK:
                    ProcessCompletedOuterTask(completingTask);
                    break;
                case STATE_WAITING_ON_INNER_TASK:
                    TrySetFromTask(completingTask, false);
                    _state = STATE_DONE;
                    break;
            }
        }

        // Runs InvokeCore from the thread pool when the completing thread lacks stack.
        private sealed class InvokeCoreAction : ITaskCompletionAction
        {
            private readonly UnwrapPromise<TResult> _promise;

            internal InvokeCoreAction(UnwrapPromise<TResult> promise)
            {
                _promise = promise;
            }

            public void Invoke(Task completingTask)
            {
                _promise.InvokeCore(completingTask);
            }

            public bool InvokeMayRunArbitraryCode => true;
        }

        private void ProcessCompletedOuterTask(Task task)
        {
            _state = STATE_WAITING_ON_INNER_TASK;

            switch (task.Status)
            {
                case TaskStatus.Canceled:
                case TaskStatus.Faulted:
                    TrySetFromTask(task, _lookForOce);
                    break;
                case TaskStatus.RanToCompletion:
                    ProcessInnerTask(task is Task<Task<TResult>> taskOfTaskOfTResult ? taskOfTaskOfTResult.Result : ((Task<Task>)task).Result);
                    break;
            }
        }

        private bool TrySetFromTask(Task task, bool lookForOce)
        {
            bool result = false;
            switch (task.Status)
            {
                case TaskStatus.Canceled:
                    result = TrySetCanceled(task.CancellationToken, task.GetCancellationException());
                    break;

                case TaskStatus.Faulted:
                    List<Exception> exceptions = task.GetExceptionList();
                    if (lookForOce && exceptions.Count > 0 && exceptions[0] is OperationCanceledException oce)
                    {
                        result = TrySetCanceled(oce.CancellationToken, oce);
                    }
                    else
                    {
                        result = TrySetException(exceptions);
                    }

                    break;

                case TaskStatus.RanToCompletion:
                    result = TrySetResult(task is Task<TResult> taskTResult ? taskTResult.Result : default(TResult));
                    break;
            }

            return result;
        }

        private void ProcessInnerTask(Task task)
        {
            if (task == null)
            {
                TrySetCanceled(default(CancellationToken));
                _state = STATE_DONE;
            }
            else if (task.IsCompleted)
            {
                TrySetFromTask(task, false);
                _state = STATE_DONE;
            }
            else
            {
                task.AddCompletionAction(this);
            }
        }

        public bool InvokeMayRunArbitraryCode => true;
    }
}

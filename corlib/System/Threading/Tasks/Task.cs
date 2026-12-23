using System.Collections.Generic;
using System.Runtime.CompilerServices;

namespace System.Threading.Tasks
{
    public class Task : IDisposable, IThreadPoolWorkItem
    {
        private static readonly Task _completedTask = TaskCache.CreateCacheableTask(default(VoidTaskResult));

        // _continuationObject once the task completed: no continuation can be added any more.
        private static readonly object s_completionSentinel = new object();

        // _state holds the TaskStatus in its low bits, with CompletionReserved set by the one thread that wins the right
        // to complete the task (it stays set in every final status), DoNotDispose on the cached tasks and
        // RunContinuationsAsynchronously from the creation options, as in .NET.
        private const int StatusMask = 0xFF;
        private const int CompletionReserved = 0x100;
        private const int DoNotDispose = 0x200;
        private const int RunContinuationsAsynchronously = 0x400;

        private readonly Action _action;
        private readonly object _asyncState;
        private CancellationToken _cancellationToken;
        private volatile int _state;

        // null, one continuation (an Action or an AsyncContinuation), a List<object> of them guarded by its own monitor,
        // or s_completionSentinel (.NET's m_continuationObject).
        private volatile object _continuationObject;

        // The monitor of Wait, created by the first waiter; completion pulses it when it exists.
        private volatile object _gate;
        private Exception[] _exceptions;

        // The OperationCanceledException that canceled an async method, which awaiting the task rethrows.
        private OperationCanceledException _cancellationException;
        private bool _disposed;

        // The ExecutionContext the delegate runs under, captured at construction; null when its flow was suppressed.
        private readonly ExecutionContext _capturedContext;

        public Task(Action action) : this(action, CancellationToken.None)
        {
        }

        public Task(Action action, CancellationToken cancellationToken) : this(action, cancellationToken, null)
        {
        }

        public Task(Action<object> action, object state) : this(action, state, CancellationToken.None)
        {
        }

        public Task(Action<object> action, object state, CancellationToken cancellationToken)
            : this(CreateAction(action, state), cancellationToken, state)
        {
        }

        private Task(Action action, CancellationToken cancellationToken, object asyncState)
        {
            if (action == null)
            {
                throw new ArgumentNullException("action");
            }

            _action = action;
            _asyncState = asyncState;
            _cancellationToken = cancellationToken;
            _state = (int)TaskStatus.Created;
            _capturedContext = ExecutionContext.Capture();
        }

        internal Task(bool promiseStyle) : this(promiseStyle, null)
        {
        }

        internal Task(bool promiseStyle, object asyncState)
        {
            _asyncState = asyncState;
            _state = (int)(promiseStyle ? TaskStatus.WaitingForActivation : TaskStatus.Created);
        }

        // Records TaskCreationOptions.RunContinuationsAsynchronously; called before the new task is shared.
        internal void SetContinuationOptions(TaskCreationOptions creationOptions)
        {
            if ((creationOptions & TaskCreationOptions.RunContinuationsAsynchronously) != 0)
            {
                _state |= RunContinuationsAsynchronously;
            }
        }

        // A task that ran to completion when it was created; a cacheable one is never disposed.
        private protected Task(bool cacheable, TaskStatus completedStatus)
        {
            _state = (int)completedStatus | CompletionReserved | (cacheable ? DoNotDispose : 0);
            _continuationObject = s_completionSentinel;
        }

        public static Task CompletedTask => _completedTask;

        // A task started on the thread pool for state, as Task.Factory.StartNew(action, state, cancellationToken,
        // TaskCreationOptions.DenyChildAttach, TaskScheduler.Default) does for the async members of the IO classes.
        internal static Task StartOnPool(Action<object> action, object state, CancellationToken cancellationToken)
        {
            Task task = new Task(action, state, cancellationToken);
            task.Start();
            return task;
        }

        internal static Task<TResult> StartOnPool<TResult>(Func<object, TResult> function, object state)
        {
            Task<TResult> task = new Task<TResult>(() => function(state));
            task.Start();
            return task;
        }
        public object AsyncState => _asyncState;
        public TaskStatus Status => (TaskStatus)(_state & StatusMask);
        public bool IsCompleted => IsFinalStatus(Status);
        public bool IsCompletedSuccessfully => Status == TaskStatus.RanToCompletion;
        public bool IsCanceled => Status == TaskStatus.Canceled;
        public bool IsFaulted => Status == TaskStatus.Faulted;
        public AggregateException Exception => _exceptions == null ? null : new AggregateException(_exceptions);
        internal CancellationToken CancellationToken => _cancellationToken;

        public void Start()
        {
            ThrowIfDisposed();

            if (Interlocked.CompareExchange(ref _state, (int)TaskStatus.WaitingToRun, (int)TaskStatus.Created) != (int)TaskStatus.Created)
            {
                throw new InvalidOperationException("Start may not be called on a task that has already started or is promise-based.");
            }

            try
            {
                ThreadPool.UnsafeQueueUserWorkItemInternal(this);
            }
            catch (Exception e)
            {
                // The task could not be queued: it faults with the failure, which Start throws too, as in .NET.
                TaskSchedulerException failure = new TaskSchedulerException(e);
                Finish(TaskStatus.Faulted, new Exception[] { failure }, CancellationToken.None);
                throw failure;
            }
        }

        // Run by a thread-pool worker once Start queued the task.
        void IThreadPoolWorkItem.Execute()
        {
            ExecuteEntry();
        }

        public void RunSynchronously()
        {
            ThrowIfDisposed();

            if (Interlocked.CompareExchange(ref _state, (int)TaskStatus.WaitingToRun, (int)TaskStatus.Created) != (int)TaskStatus.Created)
            {
                throw new InvalidOperationException("RunSynchronously may only be called on a task in the Created state.");
            }

            ExecuteEntry();
        }

        public void Wait()
        {
            Wait(-1);
        }

        public void Wait(CancellationToken cancellationToken)
        {
            Wait(-1, cancellationToken);
        }

        public bool Wait(int millisecondsTimeout)
        {
            return Wait(millisecondsTimeout, CancellationToken.None);
        }

        public bool Wait(int millisecondsTimeout, CancellationToken cancellationToken)
        {
            if (millisecondsTimeout < -1)
            {
                throw new ArgumentOutOfRangeException("millisecondsTimeout");
            }

            bool completed = WaitWithoutThrow(millisecondsTimeout, cancellationToken);
            if (!completed)
            {
                return false;
            }

            ThrowIfExceptional(true);
            return true;
        }

        public bool Wait(TimeSpan timeout)
        {
            return Wait(timeout, CancellationToken.None);
        }

        public bool Wait(TimeSpan timeout, CancellationToken cancellationToken)
        {
            return Wait(GetMillisecondsTimeout(timeout, "timeout"), cancellationToken);
        }

        public Task ContinueWith(Action<Task> continuationAction)
        {
            if (continuationAction == null)
            {
                throw new ArgumentNullException("continuationAction");
            }

            Task continuationTask = new Task(() => continuationAction(this));
            RegisterContinuation(continuationTask.Start);
            return continuationTask;
        }

        public Task<TResult> ContinueWith<TResult>(Func<Task, TResult> continuationFunction)
        {
            if (continuationFunction == null)
            {
                throw new ArgumentNullException("continuationFunction");
            }

            Task<TResult> continuationTask = new Task<TResult>(() => continuationFunction(this));
            RegisterContinuation(continuationTask.Start);
            return continuationTask;
        }

        public TaskAwaiter GetAwaiter()
        {
            return new TaskAwaiter(this);
        }

        public ConfiguredTaskAwaitable ConfigureAwait(bool continueOnCapturedContext)
        {
            return new ConfiguredTaskAwaitable(this, continueOnCapturedContext);
        }

        public static Task Run(Action action)
        {
            return Run(action, CancellationToken.None);
        }

        public static Task Run(Action action, CancellationToken cancellationToken)
        {
            Task task = new Task(action, cancellationToken);
            task.Start();
            return task;
        }

        public static Task<TResult> Run<TResult>(Func<TResult> function)
        {
            return Run(function, CancellationToken.None);
        }

        public static Task<TResult> Run<TResult>(Func<TResult> function, CancellationToken cancellationToken)
        {
            Task<TResult> task = new Task<TResult>(function, cancellationToken);
            task.Start();
            return task;
        }

        public static Task Run(Func<Task> function)
        {
            return RunUnwrapped(function, CancellationToken.None);
        }

        public static Task Run(Func<Task> function, CancellationToken cancellationToken)
        {
            return RunUnwrapped(function, cancellationToken);
        }

        private static Task RunUnwrapped(Func<Task> function, CancellationToken cancellationToken)
        {
            if (function == null)
            {
                throw new ArgumentNullException("function");
            }
            if (cancellationToken.IsCancellationRequested)
            {
                return FromCanceled(cancellationToken);
            }

            TaskCompletionSource<object> source = new TaskCompletionSource<object>();
            Task launcher = new Task(() =>
            {
                try
                {
                    cancellationToken.ThrowIfCancellationRequested();
                    Task inner = function();
                    if (inner == null)
                    {
                        source.TrySetCanceled();
                    }
                    else
                    {
                        inner.RegisterContinuation(() => PropagateCompletion(inner, source));
                    }
                }
                catch (Exception exception)
                {
                    if (exception is OperationCanceledException canceled && cancellationToken.IsCancellationRequested &&
                        canceled.CancellationToken == cancellationToken)
                    {
                        source.TrySetCanceled(cancellationToken);
                    }
                    else
                    {
                        source.TrySetException(exception);
                    }
                }
            });
            launcher.Start();
            return source.Task;
        }

        public static Task<TResult> Run<TResult>(Func<Task<TResult>> function)
        {
            return RunUnwrapped(function, CancellationToken.None);
        }

        public static Task<TResult> Run<TResult>(Func<Task<TResult>> function, CancellationToken cancellationToken)
        {
            return RunUnwrapped(function, cancellationToken);
        }

        private static Task<TResult> RunUnwrapped<TResult>(Func<Task<TResult>> function, CancellationToken cancellationToken)
        {
            if (function == null)
            {
                throw new ArgumentNullException("function");
            }
            if (cancellationToken.IsCancellationRequested)
            {
                return FromCanceled<TResult>(cancellationToken);
            }

            TaskCompletionSource<TResult> source = new TaskCompletionSource<TResult>();
            Task launcher = new Task(() =>
            {
                try
                {
                    cancellationToken.ThrowIfCancellationRequested();
                    Task<TResult> inner = function();
                    if (inner == null)
                    {
                        source.TrySetCanceled();
                    }
                    else
                    {
                        inner.RegisterContinuation(() => PropagateCompletion(inner, source));
                    }
                }
                catch (Exception exception)
                {
                    if (exception is OperationCanceledException canceled && cancellationToken.IsCancellationRequested &&
                        canceled.CancellationToken == cancellationToken)
                    {
                        source.TrySetCanceled(cancellationToken);
                    }
                    else
                    {
                        source.TrySetException(exception);
                    }
                }
            });
            launcher.Start();
            return source.Task;
        }

        public static Task<TResult> FromResult<TResult>(TResult result)
        {
            return TaskCache<TResult>.FromResult(result);
        }

        public static Task FromException(Exception exception)
        {
            if (exception == null)
            {
                throw new ArgumentNullException("exception");
            }

            Task task = new Task(true);
            task.TrySetException(exception);
            return task;
        }

        public static Task<TResult> FromException<TResult>(Exception exception)
        {
            if (exception == null)
            {
                throw new ArgumentNullException("exception");
            }

            Task<TResult> task = new Task<TResult>(true);
            task.TrySetException(exception);
            return task;
        }

        public static Task FromCanceled(CancellationToken cancellationToken)
        {
            if (!cancellationToken.IsCancellationRequested)
            {
                throw new ArgumentOutOfRangeException("cancellationToken");
            }

            Task task = new Task(true);
            task.TrySetCanceled(cancellationToken);
            return task;
        }

        public static Task<TResult> FromCanceled<TResult>(CancellationToken cancellationToken)
        {
            if (!cancellationToken.IsCancellationRequested)
            {
                throw new ArgumentOutOfRangeException("cancellationToken");
            }

            Task<TResult> task = new Task<TResult>(true);
            task.TrySetCanceled(cancellationToken);
            return task;
        }

        public static Task Delay(int millisecondsDelay)
        {
            return Delay(millisecondsDelay, CancellationToken.None);
        }

        public static Task Delay(TimeSpan delay)
        {
            return Delay(delay, CancellationToken.None);
        }

        public static Task Delay(TimeSpan delay, CancellationToken cancellationToken)
        {
            long milliseconds = (long)delay.TotalMilliseconds;
            if (milliseconds < -1 || milliseconds > Timer.MaxSupportedTimeout)
            {
                throw new ArgumentOutOfRangeException(nameof(delay), SR.Task_InvalidTimerTimeSpan);
            }

            return Delay((uint)milliseconds, cancellationToken);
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

            if (millisecondsDelay == Timeout.UnsignedInfinite && !cancellationToken.CanBeCanceled)
            {
                return new TaskCompletionSource<object>().Task;
            }

            return new DelayPromise(millisecondsDelay, cancellationToken).Task;
        }

        // The task of Task.Delay: completed by a timer of the timer queue, or canceled by the token, whichever comes
        // first; the other one is then stopped.
        private sealed class DelayPromise
        {
            private readonly TaskCompletionSource<object> _source = new TaskCompletionSource<object>();
            private readonly CancellationToken _cancellationToken;
            private readonly TimerQueueTimer _timer;
            private CancellationTokenRegistration _registration;

            private static readonly TimerCallback s_timerCallback = state => ((DelayPromise)state).Complete();

            internal DelayPromise(uint millisecondsDelay, CancellationToken cancellationToken)
            {
                _cancellationToken = cancellationToken;
                if (millisecondsDelay != Timeout.UnsignedInfinite)
                {
                    _timer = new TimerQueueTimer(s_timerCallback, this);
                    _timer.Change(millisecondsDelay, Timeout.UnsignedInfinite);
                }
                if (cancellationToken.CanBeCanceled)
                {
                    _registration = cancellationToken.UnsafeRegister(state => ((DelayPromise)state).Cancel(), this);
                }
            }

            internal Task Task => _source.Task;

            private void Complete()
            {
                if (_source.TrySetResult(null))
                {
                    _registration.Dispose();
                }
            }

            private void Cancel()
            {
                if (_source.TrySetCanceled(_cancellationToken))
                {
                    _timer?.Dispose();
                }
            }
        }

        public static void WaitAll(params Task[] tasks)
        {
            WaitAllCore(tasks, -1);
        }

        public static bool WaitAll(Task[] tasks, int millisecondsTimeout)
        {
            if (millisecondsTimeout < -1)
            {
                throw new ArgumentOutOfRangeException("millisecondsTimeout");
            }

            return WaitAllCore(tasks, millisecondsTimeout);
        }

        public static bool WaitAll(Task[] tasks, TimeSpan timeout)
        {
            return WaitAll(tasks, GetMillisecondsTimeout(timeout, "timeout"));
        }

        public static void WaitAll(Task[] tasks, CancellationToken cancellationToken)
        {
            WaitAllCore(tasks, -1, cancellationToken);
        }

        public static bool WaitAll(Task[] tasks, int millisecondsTimeout, CancellationToken cancellationToken)
        {
            if (millisecondsTimeout < -1)
            {
                throw new ArgumentOutOfRangeException("millisecondsTimeout");
            }

            return WaitAllCore(tasks, millisecondsTimeout, cancellationToken);
        }

        private static bool WaitAllCore(Task[] tasks, int millisecondsTimeout)
        {
            return WaitAllCore(tasks, millisecondsTimeout, CancellationToken.None);
        }

        private static bool WaitAllCore(Task[] tasks, int millisecondsTimeout, CancellationToken cancellationToken)
        {
            Task[] copy = ValidateTaskArray(tasks, true, true);
            List<Exception> exceptions = null;
            bool canceled = false;
            int start = Environment.TickCount;
            for (int i = 0; i < copy.Length; i++)
            {
                int remaining = RemainingTimeout(start, millisecondsTimeout);
                if (!copy[i].WaitWithoutThrow(remaining, cancellationToken))
                {
                    return false;
                }

                Exception[] taskExceptions = copy[i]._exceptions;
                if (taskExceptions != null)
                {
                    if (exceptions == null)
                    {
                        exceptions = new List<Exception>();
                    }

                    for (int exceptionIndex = 0; exceptionIndex < taskExceptions.Length; exceptionIndex++)
                    {
                        exceptions.Add(taskExceptions[exceptionIndex]);
                    }
                }

                canceled |= copy[i].IsCanceled;
            }

            if (exceptions != null)
            {
                throw new AggregateException(exceptions.ToArray());
            }
            if (canceled)
            {
                throw new AggregateException(new TaskCanceledException());
            }

            return true;
        }

        public static Task WhenAll(params Task[] tasks)
        {
            Task[] copy = ValidateTaskArray(tasks, true);

            if (copy.Length == 0)
            {
                return CompletedTask;
            }

            TaskCompletionSource<object> source = new TaskCompletionSource<object>();
            WhenAllCoordinator coordinator = new WhenAllCoordinator(copy.Length, source);
            for (int i = 0; i < copy.Length; i++)
            {
                int taskIndex = i;
                Task observedTask = copy[i];
                observedTask.RegisterContinuation(() => coordinator.Complete(observedTask, taskIndex));
            }

            return source.Task;
        }

        public static Task<TResult[]> WhenAll<TResult>(params Task<TResult>[] tasks)
        {
            Task<TResult>[] copy = ValidateTaskArray(tasks, true);
            if (copy.Length == 0)
            {
                return FromResult(new TResult[0]);
            }

            TaskCompletionSource<TResult[]> source = new TaskCompletionSource<TResult[]>();
            WhenAllCoordinator<TResult> coordinator = new WhenAllCoordinator<TResult>(copy, source);
            for (int i = 0; i < copy.Length; i++)
            {
                int resultIndex = i;
                Task<TResult> observedTask = copy[i];
                observedTask.RegisterContinuation(() => coordinator.Complete(observedTask, resultIndex));
            }

            return source.Task;
        }

        public static Task<Task> WhenAny(params Task[] tasks)
        {
            Task[] copy = ValidateTaskArray(tasks, false);
            TaskCompletionSource<Task> source = new TaskCompletionSource<Task>();
            WhenAnyCoordinator coordinator = new WhenAnyCoordinator(source);
            for (int i = 0; i < copy.Length; i++)
            {
                Task observedTask = copy[i];
                observedTask.RegisterContinuation(() => coordinator.Complete(observedTask));
            }

            return source.Task;
        }

        public static Task<Task<TResult>> WhenAny<TResult>(params Task<TResult>[] tasks)
        {
            Task<TResult>[] copy = ValidateTaskArray(tasks, false);
            TaskCompletionSource<Task<TResult>> source = new TaskCompletionSource<Task<TResult>>();
            WhenAnyCoordinator<TResult> coordinator = new WhenAnyCoordinator<TResult>(source);
            for (int i = 0; i < copy.Length; i++)
            {
                Task<TResult> observedTask = copy[i];
                observedTask.RegisterContinuation(() => coordinator.Complete(observedTask));
            }

            return source.Task;
        }

        public static Task WhenAll(IEnumerable<Task> tasks)
        {
            ArgumentNullException.ThrowIfNull(tasks);
            return WhenAll(new List<Task>(tasks).ToArray());
        }

        public static Task<TResult[]> WhenAll<TResult>(IEnumerable<Task<TResult>> tasks)
        {
            ArgumentNullException.ThrowIfNull(tasks);
            return WhenAll(new List<Task<TResult>>(tasks).ToArray());
        }

        public static Task<Task> WhenAny(IEnumerable<Task> tasks)
        {
            ArgumentNullException.ThrowIfNull(tasks);
            return WhenAny(new List<Task>(tasks).ToArray());
        }

        public static Task<Task<TResult>> WhenAny<TResult>(IEnumerable<Task<TResult>> tasks)
        {
            ArgumentNullException.ThrowIfNull(tasks);
            return WhenAny(new List<Task<TResult>>(tasks).ToArray());
        }

        public static int WaitAny(params Task[] tasks)
        {
            return WaitAny(tasks, -1);
        }

        public static int WaitAny(Task[] tasks, TimeSpan timeout)
        {
            return WaitAny(tasks, GetMillisecondsTimeout(timeout, "timeout"));
        }

        public static int WaitAny(Task[] tasks, CancellationToken cancellationToken)
        {
            return WaitAny(tasks, -1, cancellationToken);
        }

        public static int WaitAny(Task[] tasks, int millisecondsTimeout)
        {
            return WaitAny(tasks, millisecondsTimeout, CancellationToken.None);
        }

        public static int WaitAny(Task[] tasks, int millisecondsTimeout, CancellationToken cancellationToken)
        {
            if (millisecondsTimeout < -1)
            {
                throw new ArgumentOutOfRangeException("millisecondsTimeout");
            }

            Task[] copy = ValidateTaskArray(tasks, true, true);
            if (copy.Length == 0)
            {
                return -1;
            }
            Task<Task> completion = WhenAny(copy);
            if (!completion.Wait(millisecondsTimeout, cancellationToken))
            {
                return -1;
            }

            Task completedTask = completion.Result;
            for (int i = 0; i < copy.Length; i++)
            {
                if (object.ReferenceEquals(copy[i], completedTask))
                {
                    return i;
                }
            }

            throw new InvalidOperationException("The completed task was not present in the input array.");
        }

        internal static Task Unwrap(Task<Task> task)
        {
            if (task == null)
            {
                throw new ArgumentNullException("task");
            }

            TaskCompletionSource<object> source = new TaskCompletionSource<object>();
            task.RegisterContinuation(() =>
            {
                if (!TryPropagateUnwrapFailure(task, source))
                {
                    Task inner = task.GetResultValue();
                    if (inner == null)
                    {
                        source.TrySetCanceled();
                    }
                    else
                    {
                        inner.RegisterContinuation(() => PropagateCompletion(inner, source));
                    }
                }
            });
            return source.Task;
        }

        internal static Task<TResult> Unwrap<TResult>(Task<Task<TResult>> task)
        {
            if (task == null)
            {
                throw new ArgumentNullException("task");
            }

            TaskCompletionSource<TResult> source = new TaskCompletionSource<TResult>();
            task.RegisterContinuation(() =>
            {
                if (!TryPropagateUnwrapFailure(task, source))
                {
                    Task<TResult> inner = task.GetResultValue();
                    if (inner == null)
                    {
                        source.TrySetCanceled();
                    }
                    else
                    {
                        inner.RegisterContinuation(() => PropagateCompletion(inner, source));
                    }
                }
            });
            return source.Task;
        }

        private static bool TryPropagateUnwrapFailure<TResult>(Task task, TaskCompletionSource<TResult> source)
        {
            if (task._exceptions != null)
            {
                source.TrySetException(task._exceptions);
                return true;
            }
            if (task.IsCanceled)
            {
                source.TrySetCanceled(task._cancellationToken);
                return true;
            }

            return false;
        }

        private static void PropagateCompletion(Task task, TaskCompletionSource<object> source)
        {
            if (!TryPropagateUnwrapFailure(task, source))
            {
                source.TrySetResult(null);
            }
        }

        private static void PropagateCompletion<TResult>(Task<TResult> task, TaskCompletionSource<TResult> source)
        {
            if (!TryPropagateUnwrapFailure(task, source))
            {
                source.TrySetResult(task.GetResultValue());
            }
        }

        public static YieldAwaitable Yield()
        {
            return new YieldAwaitable();
        }

        public void Dispose()
        {
            if (!IsCompleted)
            {
                throw new InvalidOperationException("A task may only be disposed after it has completed.");
            }

            if ((_state & DoNotDispose) == 0)
            {
                _disposed = true;
            }
        }

        internal void GetResultForAwaiter()
        {
            if (!IsCompleted)
            {
                WaitWithoutThrow(-1);
            }
            if (Status != TaskStatus.RanToCompletion)
            {
                ThrowIfExceptional(false);
            }
        }

        internal void WaitForResult()
        {
            if (!IsCompleted)
            {
                WaitWithoutThrow(-1);
            }
            if (Status != TaskStatus.RanToCompletion)
            {
                ThrowIfExceptional(true);
            }
        }

        internal bool TrySetResult()
        {
            return Finish(TaskStatus.RanToCompletion, null, CancellationToken.None);
        }

        internal bool TrySetException(Exception exception)
        {
            if (exception == null)
            {
                throw new ArgumentNullException("exception");
            }

            return TrySetExceptions(new Exception[] { exception });
        }

        internal bool TrySetExceptions(Exception[] exceptions)
        {
            ValidateExceptions(exceptions);
            return Finish(TaskStatus.Faulted, exceptions, CancellationToken.None);
        }

        internal bool TrySetCanceled(CancellationToken cancellationToken)
        {
            return Finish(TaskStatus.Canceled, null, cancellationToken);
        }

        // Cancels the task of an async method that threw exception: awaiting the task rethrows it, as in .NET.
        internal bool TrySetCanceled(CancellationToken cancellationToken, OperationCanceledException exception)
        {
            if (!TryReserveCompletion())
            {
                return false;
            }

            _cancellationException = exception;
            CompleteReserved(TaskStatus.Canceled, null, cancellationToken);
            return true;
        }

        protected virtual void Execute()
        {
            _action();
        }

        // Moves a queued task to Running, as .NET's TrySetStarted; false when it already completed, so it never runs.
        private bool TrySetRunning()
        {
            return Interlocked.CompareExchange(ref _state, (int)TaskStatus.Running, (int)TaskStatus.WaitingToRun) == (int)TaskStatus.WaitingToRun;
        }

        private void ExecuteEntry()
        {
            if (_cancellationToken.IsCancellationRequested)
            {
                Finish(TaskStatus.Canceled, null, _cancellationToken);
                return;
            }

            if (!TrySetRunning())
            {
                return;
            }

            // The delegate runs under the captured context; the thread's contexts are back before completion runs the
            // continuations, as with .NET's ExecutionContext.RunInternal around InnerInvoke.
            Thread currentThread = Thread.CurrentThread;
            ExecutionContext previousExecutionContext = currentThread._executionContext;
            SynchronizationContext previousSynchronizationContext = currentThread._synchronizationContext;
            ExecutionContext context = _capturedContext;
            if (context != null)
            {
                ExecutionContext.RestoreInternal(currentThread, context);
            }

            Exception failure = null;
            try
            {
                Execute();
            }
            catch (Exception exception)
            {
                failure = exception;
            }

            if (context != null)
            {
                ExecutionContext.RestoreContexts(currentThread, previousExecutionContext, previousSynchronizationContext);
            }

            if (failure == null)
            {
                Finish(TaskStatus.RanToCompletion, null, CancellationToken.None);
            }
            // Only an OperationCanceledException for the task's own token, once it is canceled, cancels the task; any
            // other exception faults it, as in .NET.
            else if (failure is OperationCanceledException canceled && _cancellationToken.IsCancellationRequested &&
                     canceled.CancellationToken == _cancellationToken)
            {
                Finish(TaskStatus.Canceled, null, _cancellationToken);
            }
            else
            {
                Finish(TaskStatus.Faulted, new Exception[] { failure }, CancellationToken.None);
            }
        }

        private bool Finish(TaskStatus finalStatus, Exception[] exceptions, CancellationToken cancellationToken)
        {
            if (!TryReserveCompletion())
            {
                return false;
            }

            CompleteReserved(finalStatus, exceptions, cancellationToken);
            return true;
        }

        // Wins the right to complete the task, which then completes only through CompleteReserved; false when another
        // thread won it (.NET's AtomicStateUpdate with TASK_STATE_COMPLETION_RESERVED).
        private protected bool TryReserveCompletion()
        {
            while (true)
            {
                int state = _state;
                if ((state & CompletionReserved) != 0)
                {
                    return false;
                }
                if (Interlocked.CompareExchange(ref _state, state | CompletionReserved, state) == state)
                {
                    return true;
                }
            }
        }

        // Publishes the final status, then runs the continuations and wakes the waiters. The status is written before the
        // continuation slot is exchanged and the gate is read, and a waiter creates the gate before it reads the status;
        // both sides are full fences, so either the waiter sees the final status or completion sees the gate.
        private protected void CompleteReserved(TaskStatus finalStatus, Exception[] exceptions, CancellationToken cancellationToken)
        {
            _exceptions = exceptions;
            if (finalStatus == TaskStatus.Canceled)
            {
                _cancellationToken = cancellationToken;
            }
            _state = (_state & ~StatusMask) | (int)finalStatus;

            object continuations = Interlocked.Exchange(ref _continuationObject, s_completionSentinel);
            object gate = _gate;
            if (gate != null)
            {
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

            if (continuations == null)
            {
                return;
            }

            // .NET's RunContinuations: an await continuation runs on this thread unless the task asked for asynchronous
            // continuations or the thread lacks stack.
            bool canInline = (_state & RunContinuationsAsynchronously) == 0 && RuntimeHelpers.TryEnsureSufficientExecutionStack();
            List<object> list = continuations as List<object>;
            if (list == null)
            {
                RunContinuation(continuations, canInline);
                return;
            }

            // Waits for an add in progress; after it no add can succeed (TryAddContinuation checks the sentinel).
            Monitor.Enter(list);
            Monitor.Exit(list);

            // Only the first await continuation may run inline: the others are scheduled first, so that they do not wait
            // behind it, as in .NET.
            if (canInline)
            {
                bool forceAsync = false;
                for (int i = 0; i < list.Count; i++)
                {
                    AsyncContinuation awaitContinuation = list[i] as AsyncContinuation;
                    if (awaitContinuation == null)
                    {
                        continue;
                    }
                    if (forceAsync)
                    {
                        list[i] = null;
                        awaitContinuation.Schedule();
                    }
                    else
                    {
                        forceAsync = true;
                    }
                }
            }
            for (int i = 0; i < list.Count; i++)
            {
                if (list[i] != null)
                {
                    RunContinuation(list[i], canInline);
                }
            }
        }

        private static void RunContinuation(object continuation, bool canInline)
        {
            AsyncContinuation awaitContinuation = continuation as AsyncContinuation;
            if (awaitContinuation != null)
            {
                awaitContinuation.RunOrSchedule(canInline);
            }
            else
            {
                ((Action)continuation)();
            }
        }

        internal void RegisterAwaitContinuation(Action continuation, bool continueOnCapturedContext, bool flowExecutionContext)
        {
            AsyncContinuation registration = new AsyncContinuation(continuation, continueOnCapturedContext, flowExecutionContext);
            if (IsCompleted || !TryAddContinuation(registration))
            {
                registration.Schedule();
            }
        }

        private void RegisterContinuation(Action continuation)
        {
            if (IsCompleted || !TryAddContinuation(continuation))
            {
                continuation();
            }
        }

        // Adds continuation for completion to run; false when the task already completed (.NET's AddTaskContinuation).
        private bool TryAddContinuation(object continuation)
        {
            while (true)
            {
                object current = _continuationObject;
                if (current == s_completionSentinel)
                {
                    return false;
                }
                if (current == null)
                {
                    if (Interlocked.CompareExchange(ref _continuationObject, continuation, null) == null)
                    {
                        return true;
                    }
                    continue;
                }

                List<object> list = current as List<object>;
                if (list == null)
                {
                    list = new List<object>();
                    list.Add(current);
                    if (Interlocked.CompareExchange(ref _continuationObject, list, current) != current)
                    {
                        continue;
                    }
                }

                Monitor.Enter(list);
                try
                {
                    if (_continuationObject == s_completionSentinel)
                    {
                        return false;
                    }
                    list.Add(continuation);
                    return true;
                }
                finally
                {
                    Monitor.Exit(list);
                }
            }
        }

        private object Gate
        {
            get
            {
                object gate = _gate;
                if (gate == null)
                {
                    gate = new object();
                    object existing = Interlocked.CompareExchange(ref _gate, gate, null);
                    if (existing != null)
                    {
                        gate = existing;
                    }
                }
                return gate;
            }
        }

        private bool WaitWithoutThrow(int millisecondsTimeout)
        {
            return WaitWithoutThrow(millisecondsTimeout, CancellationToken.None);
        }

        private bool WaitWithoutThrow(int millisecondsTimeout, CancellationToken cancellationToken)
        {
            if (IsCompleted)
            {
                return true;
            }

            int start = Environment.TickCount;
            CancellationTokenRegistration registration = cancellationToken.CanBeCanceled
                ? cancellationToken.UnsafeRegister(PulseTaskWaiters, this)
                : default(CancellationTokenRegistration);

            try
            {
                object gate = Gate;
                Monitor.Enter(gate);
                try
                {
                    while (!IsCompleted)
                    {
                        cancellationToken.ThrowIfCancellationRequested();

                        int remaining = RemainingTimeout(start, millisecondsTimeout);
                        if (remaining == 0 || !Monitor.Wait(gate, remaining))
                        {
                            return false;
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

        private static void PulseTaskWaiters(object state)
        {
            object gate = ((Task)state).Gate;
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

        private void ThrowIfExceptional(bool aggregate)
        {
            TaskStatus status = Status;
            if (status == TaskStatus.Faulted)
            {
                if (aggregate)
                {
                    throw new AggregateException(_exceptions);
                }

                throw _exceptions[0];
            }
            if (status == TaskStatus.Canceled)
            {
                if (!aggregate && _cancellationException != null)
                {
                    throw _cancellationException;
                }

                TaskCanceledException exception = new TaskCanceledException(this);
                if (aggregate)
                {
                    throw new AggregateException(exception);
                }

                throw exception;
            }
        }

        private void ThrowIfDisposed()
        {
            if (_disposed)
            {
                throw new ObjectDisposedException("Task");
            }
        }

        private static bool IsFinalStatus(TaskStatus status)
        {
            return status == TaskStatus.RanToCompletion || status == TaskStatus.Canceled || status == TaskStatus.Faulted;
        }

        private static int RemainingTimeout(int start, int millisecondsTimeout)
        {
            if (millisecondsTimeout < 0)
            {
                return -1;
            }

            uint elapsed = (uint)(Environment.TickCount - start);
            if (elapsed >= (uint)millisecondsTimeout)
            {
                return 0;
            }

            return millisecondsTimeout - (int)elapsed;
        }

        private static int GetMillisecondsTimeout(TimeSpan timeout, string parameterName)
        {
            double milliseconds = timeout.TotalMilliseconds;
            if (milliseconds < -1 || milliseconds > int.MaxValue)
            {
                throw new ArgumentOutOfRangeException(parameterName);
            }

            return (int)milliseconds;
        }

        private static Action CreateAction(Action<object> action, object state)
        {
            if (action == null)
            {
                throw new ArgumentNullException("action");
            }

            return () => action(state);
        }

        private static void ValidateExceptions(Exception[] exceptions)
        {
            if (exceptions == null)
            {
                throw new ArgumentNullException("exceptions");
            }
            if (exceptions.Length == 0)
            {
                throw new ArgumentException("The exceptions array must contain at least one exception.");
            }

            for (int i = 0; i < exceptions.Length; i++)
            {
                if (exceptions[i] == null)
                {
                    throw new ArgumentException("The exceptions array contains a null exception.");
                }
            }
        }

        // The checks of WhenAll and WhenAny, or of WaitAll and WaitAny (forWait), with their messages.
        private static Task[] ValidateTaskArray(Task[] tasks, bool allowEmpty, bool forWait = false)
        {
            if (tasks == null)
            {
                throw new ArgumentNullException("tasks");
            }
            if (!allowEmpty && tasks.Length == 0)
            {
                throw new ArgumentException(SR.Task_MultiTaskContinuation_EmptyTaskList, nameof(tasks));
            }

            Task[] copy = new Task[tasks.Length];
            for (int i = 0; i < tasks.Length; i++)
            {
                if (tasks[i] == null)
                {
                    throw new ArgumentException(forWait ? SR.Task_WaitMulti_NullTask : SR.Task_MultiTaskContinuation_NullTask, nameof(tasks));
                }

                copy[i] = tasks[i];
            }

            return copy;
        }

        private static Task<TResult>[] ValidateTaskArray<TResult>(Task<TResult>[] tasks, bool allowEmpty, bool forWait = false)
        {
            if (tasks == null)
            {
                throw new ArgumentNullException("tasks");
            }
            if (!allowEmpty && tasks.Length == 0)
            {
                throw new ArgumentException(SR.Task_MultiTaskContinuation_EmptyTaskList, nameof(tasks));
            }

            Task<TResult>[] copy = new Task<TResult>[tasks.Length];
            for (int i = 0; i < tasks.Length; i++)
            {
                if (tasks[i] == null)
                {
                    throw new ArgumentException(forWait ? SR.Task_WaitMulti_NullTask : SR.Task_MultiTaskContinuation_NullTask, nameof(tasks));
                }

                copy[i] = tasks[i];
            }

            return copy;
        }

        private static Exception[] FlattenExceptions(Exception[][] taskExceptions)
        {
            int exceptionCount = 0;
            for (int taskIndex = 0; taskIndex < taskExceptions.Length; taskIndex++)
            {
                if (taskExceptions[taskIndex] != null)
                {
                    exceptionCount += taskExceptions[taskIndex].Length;
                }
            }

            if (exceptionCount == 0)
            {
                return null;
            }

            Exception[] exceptions = new Exception[exceptionCount];
            int destinationIndex = 0;
            for (int taskIndex = 0; taskIndex < taskExceptions.Length; taskIndex++)
            {
                Exception[] current = taskExceptions[taskIndex];
                if (current == null)
                {
                    continue;
                }

                for (int exceptionIndex = 0; exceptionIndex < current.Length; exceptionIndex++)
                {
                    exceptions[destinationIndex++] = current[exceptionIndex];
                }
            }

            return exceptions;
        }

        private sealed class WhenAllCoordinator
        {
            private readonly object _gate = new object();
            private readonly TaskCompletionSource<object> _source;
            private readonly Exception[][] _taskExceptions;
            private int _remaining;
            private bool _canceled;
            private CancellationToken _cancellationToken;

            internal WhenAllCoordinator(int taskCount, TaskCompletionSource<object> source)
            {
                _remaining = taskCount;
                _source = source;
                _taskExceptions = new Exception[taskCount][];
            }

            internal void Complete(Task task, int taskIndex)
            {
                Exception[] exceptions = null;
                bool canceled = false;
                bool completed = false;
                CancellationToken cancellationToken = CancellationToken.None;

                Monitor.Enter(_gate);
                try
                {
                    if (task._exceptions != null)
                    {
                        _taskExceptions[taskIndex] = task._exceptions;
                    }
                    else if (task.IsCanceled)
                    {
                        _canceled = true;
                        if (!_cancellationToken.CanBeCanceled)
                        {
                            _cancellationToken = task._cancellationToken;
                        }
                    }

                    _remaining--;
                    if (_remaining == 0)
                    {
                        exceptions = FlattenExceptions(_taskExceptions);
                        canceled = _canceled;
                        cancellationToken = _cancellationToken;
                        completed = true;
                    }
                }
                finally
                {
                    Monitor.Exit(_gate);
                }

                if (completed)
                {
                    if (exceptions != null)
                    {
                        _source.TrySetException(exceptions);
                    }
                    else if (canceled)
                    {
                        _source.TrySetCanceled(cancellationToken);
                    }
                    else
                    {
                        _source.TrySetResult(null);
                    }
                }
            }
        }

        private sealed class WhenAllCoordinator<TResult>
        {
            private readonly object _gate = new object();
            private readonly TaskCompletionSource<TResult[]> _source;
            private readonly TResult[] _results;
            private readonly Exception[][] _taskExceptions;
            private int _remaining;
            private bool _canceled;
            private CancellationToken _cancellationToken;

            internal WhenAllCoordinator(Task<TResult>[] tasks, TaskCompletionSource<TResult[]> source)
            {
                _remaining = tasks.Length;
                _results = new TResult[tasks.Length];
                _taskExceptions = new Exception[tasks.Length][];
                _source = source;
            }

            internal void Complete(Task<TResult> task, int resultIndex)
            {
                Exception[] exceptions = null;
                bool canceled = false;
                bool completed = false;
                CancellationToken cancellationToken = CancellationToken.None;

                Monitor.Enter(_gate);
                try
                {
                    if (task._exceptions != null)
                    {
                        _taskExceptions[resultIndex] = task._exceptions;
                    }
                    else if (task.IsCanceled)
                    {
                        _canceled = true;
                        if (!_cancellationToken.CanBeCanceled)
                        {
                            _cancellationToken = task._cancellationToken;
                        }
                    }
                    else
                    {
                        _results[resultIndex] = task.GetResultValue();
                    }

                    _remaining--;
                    if (_remaining == 0)
                    {
                        exceptions = FlattenExceptions(_taskExceptions);
                        canceled = _canceled;
                        cancellationToken = _cancellationToken;
                        completed = true;
                    }
                }
                finally
                {
                    Monitor.Exit(_gate);
                }

                if (completed)
                {
                    if (exceptions != null)
                    {
                        _source.TrySetException(exceptions);
                    }
                    else if (canceled)
                    {
                        _source.TrySetCanceled(cancellationToken);
                    }
                    else
                    {
                        _source.TrySetResult(_results);
                    }
                }
            }
        }

        private sealed class WhenAnyCoordinator
        {
            private readonly object _gate = new object();
            private readonly TaskCompletionSource<Task> _source;
            private bool _completed;

            internal WhenAnyCoordinator(TaskCompletionSource<Task> source)
            {
                _source = source;
            }

            internal void Complete(Task task)
            {
                bool publish;

                Monitor.Enter(_gate);
                try
                {
                    publish = !_completed;
                    _completed = true;
                }
                finally
                {
                    Monitor.Exit(_gate);
                }

                if (publish)
                {
                    _source.TrySetResult(task);
                }
            }
        }

        private sealed class WhenAnyCoordinator<TResult>
        {
            private readonly object _gate = new object();
            private readonly TaskCompletionSource<Task<TResult>> _source;
            private bool _completed;

            internal WhenAnyCoordinator(TaskCompletionSource<Task<TResult>> source)
            {
                _source = source;
            }

            internal void Complete(Task<TResult> task)
            {
                bool publish;

                Monitor.Enter(_gate);
                try
                {
                    publish = !_completed;
                    _completed = true;
                }
                finally
                {
                    Monitor.Exit(_gate);
                }

                if (publish)
                {
                    _source.TrySetResult(task);
                }
            }
        }
    }
}

// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Threading/Tasks/FutureFactory.cs
// (adapted for IronNet: no event tracing or debugger support, no FromAsyncTrim; FromAsync of an IAsyncResult waits for
// it on a background thread, as the thread pool has no wait thread for RegisterWaitForSingleObject).

namespace System.Threading.Tasks
{
    public class TaskFactory<TResult>
    {
        private readonly CancellationToken m_defaultCancellationToken;
        private readonly TaskScheduler m_defaultScheduler;
        private readonly TaskCreationOptions m_defaultCreationOptions;
        private readonly TaskContinuationOptions m_defaultContinuationOptions;

        private TaskScheduler DefaultScheduler => m_defaultScheduler ?? TaskScheduler.Current;

        // The scheduler of the factory, else the one running the current task unless it hides it, else the default one.
        private TaskScheduler GetDefaultScheduler(Task currTask)
        {
            if (m_defaultScheduler != null)
            {
                return m_defaultScheduler;
            }
            if (currTask != null && (currTask.CreationOptions & TaskCreationOptions.HideScheduler) == 0)
            {
                return currTask.ExecutingTaskScheduler;
            }

            return TaskScheduler.Default;
        }

        public TaskFactory()
        {
        }

        public TaskFactory(CancellationToken cancellationToken)
        {
            m_defaultCancellationToken = cancellationToken;
        }

        // A null scheduler means TaskScheduler.Current.
        public TaskFactory(TaskScheduler scheduler)
        {
            m_defaultScheduler = scheduler;
        }

        public TaskFactory(TaskCreationOptions creationOptions, TaskContinuationOptions continuationOptions)
        {
            TaskFactory.CheckMultiTaskContinuationOptions(continuationOptions);
            TaskFactory.CheckCreationOptions(creationOptions);

            m_defaultCreationOptions = creationOptions;
            m_defaultContinuationOptions = continuationOptions;
        }

        public TaskFactory(CancellationToken cancellationToken, TaskCreationOptions creationOptions, TaskContinuationOptions continuationOptions, TaskScheduler scheduler)
            : this(creationOptions, continuationOptions)
        {
            m_defaultCancellationToken = cancellationToken;
            m_defaultScheduler = scheduler;
        }

        public CancellationToken CancellationToken => m_defaultCancellationToken;

        public TaskScheduler Scheduler => m_defaultScheduler;

        public TaskCreationOptions CreationOptions => m_defaultCreationOptions;

        public TaskContinuationOptions ContinuationOptions => m_defaultContinuationOptions;

        public Task<TResult> StartNew(Func<TResult> function)
        {
            Task currTask = Task.InternalCurrent;
            return Task<TResult>.StartNew(currTask, function, m_defaultCancellationToken, m_defaultCreationOptions, InternalTaskOptions.None, GetDefaultScheduler(currTask));
        }

        public Task<TResult> StartNew(Func<TResult> function, CancellationToken cancellationToken)
        {
            Task currTask = Task.InternalCurrent;
            return Task<TResult>.StartNew(currTask, function, cancellationToken, m_defaultCreationOptions, InternalTaskOptions.None, GetDefaultScheduler(currTask));
        }

        public Task<TResult> StartNew(Func<TResult> function, TaskCreationOptions creationOptions)
        {
            Task currTask = Task.InternalCurrent;
            return Task<TResult>.StartNew(currTask, function, m_defaultCancellationToken, creationOptions, InternalTaskOptions.None, GetDefaultScheduler(currTask));
        }

        public Task<TResult> StartNew(Func<TResult> function, CancellationToken cancellationToken, TaskCreationOptions creationOptions, TaskScheduler scheduler)
        {
            return Task<TResult>.StartNew(Task.InternalCurrentIfAttached(creationOptions), function, cancellationToken, creationOptions, InternalTaskOptions.None, scheduler);
        }

        public Task<TResult> StartNew(Func<object, TResult> function, object state)
        {
            Task currTask = Task.InternalCurrent;
            return Task<TResult>.StartNew(currTask, function, state, m_defaultCancellationToken, m_defaultCreationOptions, InternalTaskOptions.None, GetDefaultScheduler(currTask));
        }

        public Task<TResult> StartNew(Func<object, TResult> function, object state, CancellationToken cancellationToken)
        {
            Task currTask = Task.InternalCurrent;
            return Task<TResult>.StartNew(currTask, function, state, cancellationToken, m_defaultCreationOptions, InternalTaskOptions.None, GetDefaultScheduler(currTask));
        }

        public Task<TResult> StartNew(Func<object, TResult> function, object state, TaskCreationOptions creationOptions)
        {
            Task currTask = Task.InternalCurrent;
            return Task<TResult>.StartNew(currTask, function, state, m_defaultCancellationToken, creationOptions, InternalTaskOptions.None, GetDefaultScheduler(currTask));
        }

        public Task<TResult> StartNew(Func<object, TResult> function, object state, CancellationToken cancellationToken, TaskCreationOptions creationOptions, TaskScheduler scheduler)
        {
            return Task<TResult>.StartNew(Task.InternalCurrentIfAttached(creationOptions), function, state, cancellationToken, creationOptions, InternalTaskOptions.None, scheduler);
        }

        // Completes promise from the end method: canceled by an OperationCanceledException, faulted by another exception.
        // A promise nobody has seen yet (requiresSynchronization false) is completed without synchronization.
        private static void FromAsyncCoreLogic(IAsyncResult iar, Func<IAsyncResult, TResult> endFunction, Action<IAsyncResult> endAction, Task<TResult> promise,
            bool requiresSynchronization)
        {
            Exception ex = null;
            OperationCanceledException oce = null;
            TResult result = default(TResult);
            try
            {
                if (endFunction != null)
                {
                    result = endFunction(iar);
                }
                else
                {
                    endAction(iar);
                }
            }
            catch (OperationCanceledException caught)
            {
                oce = caught;
            }
            catch (Exception caught)
            {
                ex = caught;
            }

            if (oce != null)
            {
                promise.TrySetCanceled(oce.CancellationToken, oce);
            }
            else if (ex != null)
            {
                promise.TrySetException(ex);
            }
            else if (requiresSynchronization)
            {
                promise.TrySetResult(result);
            }
            else
            {
                promise.DangerousSetResult(result);
            }
        }

        public Task<TResult> FromAsync(IAsyncResult asyncResult, Func<IAsyncResult, TResult> endMethod)
        {
            return FromAsyncImpl(asyncResult, endMethod, null, m_defaultCreationOptions, DefaultScheduler);
        }

        public Task<TResult> FromAsync(IAsyncResult asyncResult, Func<IAsyncResult, TResult> endMethod, TaskCreationOptions creationOptions)
        {
            return FromAsyncImpl(asyncResult, endMethod, null, creationOptions, DefaultScheduler);
        }

        public Task<TResult> FromAsync(IAsyncResult asyncResult, Func<IAsyncResult, TResult> endMethod, TaskCreationOptions creationOptions, TaskScheduler scheduler)
        {
            return FromAsyncImpl(asyncResult, endMethod, null, creationOptions, scheduler);
        }

        // The end method runs as a task on scheduler once asyncResult completed; the promise takes its outcome.
        internal static Task<TResult> FromAsyncImpl(IAsyncResult asyncResult, Func<IAsyncResult, TResult> endFunction, Action<IAsyncResult> endAction,
            TaskCreationOptions creationOptions, TaskScheduler scheduler)
        {
            if (asyncResult == null)
            {
                throw new ArgumentNullException(nameof(asyncResult));
            }
            if (endFunction == null && endAction == null)
            {
                throw new ArgumentNullException("endMethod");
            }
            if (scheduler == null)
            {
                throw new ArgumentNullException(nameof(scheduler));
            }

            TaskFactory.CheckFromAsyncOptions(creationOptions, false);

            Task<TResult> promise = new Task<TResult>((object)null, creationOptions);
            Task t = new Task(new Action<object>(delegate
            {
                FromAsyncCoreLogic(asyncResult, endFunction, endAction, promise, true);
            }), null, null, default(CancellationToken), TaskCreationOptions.None, InternalTaskOptions.None, null);

            if (asyncResult.IsCompleted)
            {
                RunEndTask(t, scheduler, promise);
            }
            else
            {
                WaitHandle waitHandle = asyncResult.AsyncWaitHandle;
                Thread waiter = new Thread(() =>
                {
                    waitHandle.WaitOne();
                    RunEndTask(t, scheduler, promise);
                });
                waiter.IsBackground = true;
                waiter.UnsafeStart();
            }

            return promise;
        }

        // A scheduler failure faults the promise.
        private static void RunEndTask(Task t, TaskScheduler scheduler, Task<TResult> promise)
        {
            try
            {
                t.InternalRunSynchronously(scheduler, false);
            }
            catch (Exception e)
            {
                promise.TrySetException(e);
            }
        }

        public Task<TResult> FromAsync(Func<AsyncCallback, object, IAsyncResult> beginMethod, Func<IAsyncResult, TResult> endMethod, object state)
        {
            return FromAsyncImpl(beginMethod, endMethod, null, state, m_defaultCreationOptions);
        }

        public Task<TResult> FromAsync(Func<AsyncCallback, object, IAsyncResult> beginMethod, Func<IAsyncResult, TResult> endMethod, object state, TaskCreationOptions creationOptions)
        {
            return FromAsyncImpl(beginMethod, endMethod, null, state, creationOptions);
        }

        // The end method runs from the callback of the begin method, or here when the operation completed synchronously. A
        // begin method that throws leaves the promise completed and the exception propagates.
        internal static Task<TResult> FromAsyncImpl(Func<AsyncCallback, object, IAsyncResult> beginMethod, Func<IAsyncResult, TResult> endFunction, Action<IAsyncResult> endAction,
            object state, TaskCreationOptions creationOptions)
        {
            if (beginMethod == null)
            {
                throw new ArgumentNullException(nameof(beginMethod));
            }
            if (endFunction == null && endAction == null)
            {
                throw new ArgumentNullException("endMethod");
            }

            TaskFactory.CheckFromAsyncOptions(creationOptions, true);

            Task<TResult> promise = new Task<TResult>(state, creationOptions);
            try
            {
                IAsyncResult asyncResult = beginMethod(iar =>
                {
                    if (!iar.CompletedSynchronously)
                    {
                        FromAsyncCoreLogic(iar, endFunction, endAction, promise, true);
                    }
                }, state);

                if (asyncResult.CompletedSynchronously)
                {
                    FromAsyncCoreLogic(asyncResult, endFunction, endAction, promise, false);
                }
            }
            catch
            {
                promise.TrySetResult();
                throw;
            }

            return promise;
        }

        public Task<TResult> FromAsync<TArg1>(Func<TArg1, AsyncCallback, object, IAsyncResult> beginMethod, Func<IAsyncResult, TResult> endMethod, TArg1 arg1, object state)
        {
            return FromAsyncImpl(beginMethod, endMethod, null, arg1, state, m_defaultCreationOptions);
        }

        public Task<TResult> FromAsync<TArg1>(Func<TArg1, AsyncCallback, object, IAsyncResult> beginMethod, Func<IAsyncResult, TResult> endMethod, TArg1 arg1, object state,
            TaskCreationOptions creationOptions)
        {
            return FromAsyncImpl(beginMethod, endMethod, null, arg1, state, creationOptions);
        }

        // .NET names the end method endFunction in this overload's ArgumentNullException.
        internal static Task<TResult> FromAsyncImpl<TArg1>(Func<TArg1, AsyncCallback, object, IAsyncResult> beginMethod, Func<IAsyncResult, TResult> endFunction,
            Action<IAsyncResult> endAction, TArg1 arg1, object state, TaskCreationOptions creationOptions)
        {
            if (beginMethod == null)
            {
                throw new ArgumentNullException(nameof(beginMethod));
            }
            if (endFunction == null && endAction == null)
            {
                throw new ArgumentNullException(nameof(endFunction));
            }

            TaskFactory.CheckFromAsyncOptions(creationOptions, true);

            Task<TResult> promise = new Task<TResult>(state, creationOptions);
            try
            {
                IAsyncResult asyncResult = beginMethod(arg1, iar =>
                {
                    if (!iar.CompletedSynchronously)
                    {
                        FromAsyncCoreLogic(iar, endFunction, endAction, promise, true);
                    }
                }, state);

                if (asyncResult.CompletedSynchronously)
                {
                    FromAsyncCoreLogic(asyncResult, endFunction, endAction, promise, false);
                }
            }
            catch
            {
                promise.TrySetResult();
                throw;
            }

            return promise;
        }

        public Task<TResult> FromAsync<TArg1, TArg2>(Func<TArg1, TArg2, AsyncCallback, object, IAsyncResult> beginMethod, Func<IAsyncResult, TResult> endMethod, TArg1 arg1,
            TArg2 arg2, object state)
        {
            return FromAsyncImpl(beginMethod, endMethod, null, arg1, arg2, state, m_defaultCreationOptions);
        }

        public Task<TResult> FromAsync<TArg1, TArg2>(Func<TArg1, TArg2, AsyncCallback, object, IAsyncResult> beginMethod, Func<IAsyncResult, TResult> endMethod, TArg1 arg1,
            TArg2 arg2, object state, TaskCreationOptions creationOptions)
        {
            return FromAsyncImpl(beginMethod, endMethod, null, arg1, arg2, state, creationOptions);
        }

        internal static Task<TResult> FromAsyncImpl<TArg1, TArg2>(Func<TArg1, TArg2, AsyncCallback, object, IAsyncResult> beginMethod, Func<IAsyncResult, TResult> endFunction,
            Action<IAsyncResult> endAction, TArg1 arg1, TArg2 arg2, object state, TaskCreationOptions creationOptions)
        {
            if (beginMethod == null)
            {
                throw new ArgumentNullException(nameof(beginMethod));
            }
            if (endFunction == null && endAction == null)
            {
                throw new ArgumentNullException("endMethod");
            }

            TaskFactory.CheckFromAsyncOptions(creationOptions, true);

            Task<TResult> promise = new Task<TResult>(state, creationOptions);
            try
            {
                IAsyncResult asyncResult = beginMethod(arg1, arg2, iar =>
                {
                    if (!iar.CompletedSynchronously)
                    {
                        FromAsyncCoreLogic(iar, endFunction, endAction, promise, true);
                    }
                }, state);

                if (asyncResult.CompletedSynchronously)
                {
                    FromAsyncCoreLogic(asyncResult, endFunction, endAction, promise, false);
                }
            }
            catch
            {
                promise.TrySetResult();
                throw;
            }

            return promise;
        }

        public Task<TResult> FromAsync<TArg1, TArg2, TArg3>(Func<TArg1, TArg2, TArg3, AsyncCallback, object, IAsyncResult> beginMethod, Func<IAsyncResult, TResult> endMethod,
            TArg1 arg1, TArg2 arg2, TArg3 arg3, object state)
        {
            return FromAsyncImpl(beginMethod, endMethod, null, arg1, arg2, arg3, state, m_defaultCreationOptions);
        }

        public Task<TResult> FromAsync<TArg1, TArg2, TArg3>(Func<TArg1, TArg2, TArg3, AsyncCallback, object, IAsyncResult> beginMethod, Func<IAsyncResult, TResult> endMethod,
            TArg1 arg1, TArg2 arg2, TArg3 arg3, object state, TaskCreationOptions creationOptions)
        {
            return FromAsyncImpl(beginMethod, endMethod, null, arg1, arg2, arg3, state, creationOptions);
        }

        internal static Task<TResult> FromAsyncImpl<TArg1, TArg2, TArg3>(Func<TArg1, TArg2, TArg3, AsyncCallback, object, IAsyncResult> beginMethod,
            Func<IAsyncResult, TResult> endFunction, Action<IAsyncResult> endAction, TArg1 arg1, TArg2 arg2, TArg3 arg3, object state, TaskCreationOptions creationOptions)
        {
            if (beginMethod == null)
            {
                throw new ArgumentNullException(nameof(beginMethod));
            }
            if (endFunction == null && endAction == null)
            {
                throw new ArgumentNullException("endMethod");
            }

            TaskFactory.CheckFromAsyncOptions(creationOptions, true);

            Task<TResult> promise = new Task<TResult>(state, creationOptions);
            try
            {
                IAsyncResult asyncResult = beginMethod(arg1, arg2, arg3, iar =>
                {
                    if (!iar.CompletedSynchronously)
                    {
                        FromAsyncCoreLogic(iar, endFunction, endAction, promise, true);
                    }
                }, state);

                if (asyncResult.CompletedSynchronously)
                {
                    FromAsyncCoreLogic(asyncResult, endFunction, endAction, promise, false);
                }
            }
            catch
            {
                promise.TrySetResult();
                throw;
            }

            return promise;
        }

        private static Task<TResult> CreateCanceledTask(TaskContinuationOptions continuationOptions, CancellationToken ct)
        {
            Task.CreationOptionsFromContinuationOptions(continuationOptions, out TaskCreationOptions tco, out _);
            return new Task<TResult>(true, default(TResult), tco, ct);
        }

        public Task<TResult> ContinueWhenAll(Task[] tasks, Func<Task[], TResult> continuationFunction)
        {
            ArgumentNullException.ThrowIfNull(continuationFunction);
            return ContinueWhenAllImpl(tasks, continuationFunction, null, m_defaultContinuationOptions, m_defaultCancellationToken, DefaultScheduler);
        }

        public Task<TResult> ContinueWhenAll(Task[] tasks, Func<Task[], TResult> continuationFunction, CancellationToken cancellationToken)
        {
            ArgumentNullException.ThrowIfNull(continuationFunction);
            return ContinueWhenAllImpl(tasks, continuationFunction, null, m_defaultContinuationOptions, cancellationToken, DefaultScheduler);
        }

        public Task<TResult> ContinueWhenAll(Task[] tasks, Func<Task[], TResult> continuationFunction, TaskContinuationOptions continuationOptions)
        {
            ArgumentNullException.ThrowIfNull(continuationFunction);
            return ContinueWhenAllImpl(tasks, continuationFunction, null, continuationOptions, m_defaultCancellationToken, DefaultScheduler);
        }

        public Task<TResult> ContinueWhenAll(Task[] tasks, Func<Task[], TResult> continuationFunction, CancellationToken cancellationToken,
            TaskContinuationOptions continuationOptions, TaskScheduler scheduler)
        {
            ArgumentNullException.ThrowIfNull(continuationFunction);
            return ContinueWhenAllImpl(tasks, continuationFunction, null, continuationOptions, cancellationToken, scheduler);
        }

        public Task<TResult> ContinueWhenAll<TAntecedentResult>(Task<TAntecedentResult>[] tasks, Func<Task<TAntecedentResult>[], TResult> continuationFunction)
        {
            ArgumentNullException.ThrowIfNull(continuationFunction);
            return ContinueWhenAllImpl(tasks, continuationFunction, null, m_defaultContinuationOptions, m_defaultCancellationToken, DefaultScheduler);
        }

        public Task<TResult> ContinueWhenAll<TAntecedentResult>(Task<TAntecedentResult>[] tasks, Func<Task<TAntecedentResult>[], TResult> continuationFunction,
            CancellationToken cancellationToken)
        {
            ArgumentNullException.ThrowIfNull(continuationFunction);
            return ContinueWhenAllImpl(tasks, continuationFunction, null, m_defaultContinuationOptions, cancellationToken, DefaultScheduler);
        }

        public Task<TResult> ContinueWhenAll<TAntecedentResult>(Task<TAntecedentResult>[] tasks, Func<Task<TAntecedentResult>[], TResult> continuationFunction,
            TaskContinuationOptions continuationOptions)
        {
            ArgumentNullException.ThrowIfNull(continuationFunction);
            return ContinueWhenAllImpl(tasks, continuationFunction, null, continuationOptions, m_defaultCancellationToken, DefaultScheduler);
        }

        public Task<TResult> ContinueWhenAll<TAntecedentResult>(Task<TAntecedentResult>[] tasks, Func<Task<TAntecedentResult>[], TResult> continuationFunction,
            CancellationToken cancellationToken, TaskContinuationOptions continuationOptions, TaskScheduler scheduler)
        {
            ArgumentNullException.ThrowIfNull(continuationFunction);
            return ContinueWhenAllImpl(tasks, continuationFunction, null, continuationOptions, cancellationToken, scheduler);
        }

        // A canceled token cancels the continuation at once unless it is LazyCancellation; otherwise it is a ContinueWith of
        // the countdown promise.
        internal static Task<TResult> ContinueWhenAllImpl<TAntecedentResult>(Task<TAntecedentResult>[] tasks, Func<Task<TAntecedentResult>[], TResult> continuationFunction,
            Action<Task<TAntecedentResult>[]> continuationAction, TaskContinuationOptions continuationOptions, CancellationToken cancellationToken, TaskScheduler scheduler)
        {
            TaskFactory.CheckMultiTaskContinuationOptions(continuationOptions);
            ArgumentNullException.ThrowIfNull(tasks);
            ArgumentNullException.ThrowIfNull(scheduler);

            Task<TAntecedentResult>[] tasksCopy = TaskFactory.CheckMultiContinuationTasksAndCopy(tasks);
            if (cancellationToken.IsCancellationRequested && (continuationOptions & TaskContinuationOptions.LazyCancellation) == 0)
            {
                return CreateCanceledTask(continuationOptions, cancellationToken);
            }

            Task<Task<TAntecedentResult>[]> starter = TaskFactory.CommonCWAllLogic(tasksCopy);
            if (continuationFunction != null)
            {
                return starter.ContinueWith(
                    static (completedTasks, state) => ((Func<Task<TAntecedentResult>[], TResult>)state)(completedTasks.Result),
                    continuationFunction, scheduler, cancellationToken, continuationOptions);
            }

            return starter.ContinueWith(
                static (completedTasks, state) =>
                {
                    ((Action<Task<TAntecedentResult>[]>)state)(completedTasks.Result);
                    return default(TResult);
                },
                continuationAction, scheduler, cancellationToken, continuationOptions);
        }

        internal static Task<TResult> ContinueWhenAllImpl(Task[] tasks, Func<Task[], TResult> continuationFunction, Action<Task[]> continuationAction,
            TaskContinuationOptions continuationOptions, CancellationToken cancellationToken, TaskScheduler scheduler)
        {
            TaskFactory.CheckMultiTaskContinuationOptions(continuationOptions);
            ArgumentNullException.ThrowIfNull(tasks);
            ArgumentNullException.ThrowIfNull(scheduler);

            Task[] tasksCopy = TaskFactory.CheckMultiContinuationTasksAndCopy(tasks);
            if (cancellationToken.IsCancellationRequested && (continuationOptions & TaskContinuationOptions.LazyCancellation) == 0)
            {
                return CreateCanceledTask(continuationOptions, cancellationToken);
            }

            Task<Task[]> starter = TaskFactory.CommonCWAllLogic(tasksCopy);
            if (continuationFunction != null)
            {
                return starter.ContinueWith(
                    static (completedTasks, state) => ((Func<Task[], TResult>)state)(completedTasks.Result),
                    continuationFunction, scheduler, cancellationToken, continuationOptions);
            }

            return starter.ContinueWith(
                static (completedTasks, state) =>
                {
                    ((Action<Task[]>)state)(completedTasks.Result);
                    return default(TResult);
                },
                continuationAction, scheduler, cancellationToken, continuationOptions);
        }

        public Task<TResult> ContinueWhenAny(Task[] tasks, Func<Task, TResult> continuationFunction)
        {
            ArgumentNullException.ThrowIfNull(continuationFunction);
            return ContinueWhenAnyImpl(tasks, continuationFunction, null, m_defaultContinuationOptions, m_defaultCancellationToken, DefaultScheduler);
        }

        public Task<TResult> ContinueWhenAny(Task[] tasks, Func<Task, TResult> continuationFunction, CancellationToken cancellationToken)
        {
            ArgumentNullException.ThrowIfNull(continuationFunction);
            return ContinueWhenAnyImpl(tasks, continuationFunction, null, m_defaultContinuationOptions, cancellationToken, DefaultScheduler);
        }

        public Task<TResult> ContinueWhenAny(Task[] tasks, Func<Task, TResult> continuationFunction, TaskContinuationOptions continuationOptions)
        {
            ArgumentNullException.ThrowIfNull(continuationFunction);
            return ContinueWhenAnyImpl(tasks, continuationFunction, null, continuationOptions, m_defaultCancellationToken, DefaultScheduler);
        }

        public Task<TResult> ContinueWhenAny(Task[] tasks, Func<Task, TResult> continuationFunction, CancellationToken cancellationToken,
            TaskContinuationOptions continuationOptions, TaskScheduler scheduler)
        {
            ArgumentNullException.ThrowIfNull(continuationFunction);
            return ContinueWhenAnyImpl(tasks, continuationFunction, null, continuationOptions, cancellationToken, scheduler);
        }

        public Task<TResult> ContinueWhenAny<TAntecedentResult>(Task<TAntecedentResult>[] tasks, Func<Task<TAntecedentResult>, TResult> continuationFunction)
        {
            ArgumentNullException.ThrowIfNull(continuationFunction);
            return ContinueWhenAnyImpl(tasks, continuationFunction, null, m_defaultContinuationOptions, m_defaultCancellationToken, DefaultScheduler);
        }

        public Task<TResult> ContinueWhenAny<TAntecedentResult>(Task<TAntecedentResult>[] tasks, Func<Task<TAntecedentResult>, TResult> continuationFunction,
            CancellationToken cancellationToken)
        {
            ArgumentNullException.ThrowIfNull(continuationFunction);
            return ContinueWhenAnyImpl(tasks, continuationFunction, null, m_defaultContinuationOptions, cancellationToken, DefaultScheduler);
        }

        public Task<TResult> ContinueWhenAny<TAntecedentResult>(Task<TAntecedentResult>[] tasks, Func<Task<TAntecedentResult>, TResult> continuationFunction,
            TaskContinuationOptions continuationOptions)
        {
            ArgumentNullException.ThrowIfNull(continuationFunction);
            return ContinueWhenAnyImpl(tasks, continuationFunction, null, continuationOptions, m_defaultCancellationToken, DefaultScheduler);
        }

        public Task<TResult> ContinueWhenAny<TAntecedentResult>(Task<TAntecedentResult>[] tasks, Func<Task<TAntecedentResult>, TResult> continuationFunction,
            CancellationToken cancellationToken, TaskContinuationOptions continuationOptions, TaskScheduler scheduler)
        {
            ArgumentNullException.ThrowIfNull(continuationFunction);
            return ContinueWhenAnyImpl(tasks, continuationFunction, null, continuationOptions, cancellationToken, scheduler);
        }

        // Unlike ContinueWhenAll, the first-completed promise is set up before the token is checked.
        internal static Task<TResult> ContinueWhenAnyImpl(Task[] tasks, Func<Task, TResult> continuationFunction, Action<Task> continuationAction,
            TaskContinuationOptions continuationOptions, CancellationToken cancellationToken, TaskScheduler scheduler)
        {
            TaskFactory.CheckMultiTaskContinuationOptions(continuationOptions);
            ArgumentNullException.ThrowIfNull(tasks);
            if (tasks.Length == 0)
            {
                throw new ArgumentException(SR.Task_MultiTaskContinuation_EmptyTaskList, nameof(tasks));
            }
            ArgumentNullException.ThrowIfNull(scheduler);

            Task<Task> starter = TaskFactory.CommonCWAnyLogic(tasks);
            if (cancellationToken.IsCancellationRequested && (continuationOptions & TaskContinuationOptions.LazyCancellation) == 0)
            {
                return CreateCanceledTask(continuationOptions, cancellationToken);
            }

            if (continuationFunction != null)
            {
                return starter.ContinueWith(
                    static (completedTask, state) => ((Func<Task, TResult>)state)(completedTask.Result),
                    continuationFunction, scheduler, cancellationToken, continuationOptions);
            }

            return starter.ContinueWith(
                static (completedTask, state) =>
                {
                    ((Action<Task>)state)(completedTask.Result);
                    return default(TResult);
                },
                continuationAction, scheduler, cancellationToken, continuationOptions);
        }

        internal static Task<TResult> ContinueWhenAnyImpl<TAntecedentResult>(Task<TAntecedentResult>[] tasks, Func<Task<TAntecedentResult>, TResult> continuationFunction,
            Action<Task<TAntecedentResult>> continuationAction, TaskContinuationOptions continuationOptions, CancellationToken cancellationToken, TaskScheduler scheduler)
        {
            TaskFactory.CheckMultiTaskContinuationOptions(continuationOptions);
            ArgumentNullException.ThrowIfNull(tasks);
            if (tasks.Length == 0)
            {
                throw new ArgumentException(SR.Task_MultiTaskContinuation_EmptyTaskList, nameof(tasks));
            }
            ArgumentNullException.ThrowIfNull(scheduler);

            Task<Task<TAntecedentResult>> starter = TaskFactory.CommonCWAnyLogic(tasks);
            if (cancellationToken.IsCancellationRequested && (continuationOptions & TaskContinuationOptions.LazyCancellation) == 0)
            {
                return CreateCanceledTask(continuationOptions, cancellationToken);
            }

            if (continuationFunction != null)
            {
                return starter.ContinueWith(
                    static (completedTask, state) => ((Func<Task<TAntecedentResult>, TResult>)state)(completedTask.Result),
                    continuationFunction, scheduler, cancellationToken, continuationOptions);
            }

            return starter.ContinueWith(
                static (completedTask, state) =>
                {
                    ((Action<Task<TAntecedentResult>>)state)(completedTask.Result);
                    return default(TResult);
                },
                continuationAction, scheduler, cancellationToken, continuationOptions);
        }
    }
}

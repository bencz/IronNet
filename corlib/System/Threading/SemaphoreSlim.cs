// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Threading/SemaphoreSlim.cs
// (adapted for IronNet: a lock object and a disposed flag instead of StrongBox<bool>; no spinning before a blocking
// wait; a timed or cancelable WaitAsync waits for its waiter, a Task.Delay or the token with Task.WhenAny instead of
// Task.WaitAsync, and resumes on the thread pool after a cancellation as ConfigureAwaitOptions.ForceYielding does).

using System.Runtime.CompilerServices;
using System.Threading.Tasks;

namespace System.Threading
{
    public class SemaphoreSlim : IDisposable
    {
        // The count can be read without the lock (CurrentCount, the fast checks of Wait); it is written under the lock.
        private volatile int m_currentCount;
        private readonly int m_maxCount;

        // Threads blocked in Wait, and how many of them Release pulsed and have not woken up yet.
        private int m_waitCount;
        private int m_countOfWaitersPulsedToWake;

        private readonly object m_lockObj;
        private volatile bool m_disposed;

        // Set on first use of AvailableWaitHandle; signaled while the count is not zero.
        private volatile ManualResetEvent m_waitHandle;

        // Asynchronous waiters in FIFO order (head first), guarded by m_lockObj.
        private TaskNode m_asyncHead;
        private TaskNode m_asyncTail;

        private const int NO_MAXIMUM = int.MaxValue;

        private static readonly Action<object> s_cancellationTokenCanceledEventHandler = CancellationTokenCanceledEventHandler;

        // An asynchronous waiter: completed with true by Release. Its continuations never run inside Release.
        private sealed class TaskNode : Task<bool>
        {
            internal TaskNode Prev;
            internal TaskNode Next;

            internal TaskNode() : base(true)
            {
                SetContinuationOptions(TaskCreationOptions.RunContinuationsAsynchronously);
            }
        }

        public int CurrentCount => m_currentCount;

        public WaitHandle AvailableWaitHandle
        {
            get
            {
                CheckDispose();
                if (m_waitHandle == null)
                {
                    lock (m_lockObj)
                    {
                        if (m_waitHandle == null)
                        {
                            m_waitHandle = new ManualResetEvent(m_currentCount != 0);
                        }
                    }
                }

                return m_waitHandle;
            }
        }

        public SemaphoreSlim(int initialCount) : this(initialCount, NO_MAXIMUM)
        {
        }

        public SemaphoreSlim(int initialCount, int maxCount)
        {
            if (initialCount < 0 || initialCount > maxCount)
            {
                throw new ArgumentOutOfRangeException(nameof(initialCount), initialCount, SR.SemaphoreSlim_ctor_InitialCountWrong);
            }
            if (maxCount <= 0)
            {
                throw new ArgumentOutOfRangeException(nameof(maxCount), maxCount, SR.SemaphoreSlim_ctor_MaxCountWrong);
            }

            m_maxCount = maxCount;
            m_currentCount = initialCount;
            m_lockObj = new object();
        }

        public void Wait()
        {
            WaitCore(Timeout.Infinite, CancellationToken.None);
        }

        public void Wait(CancellationToken cancellationToken)
        {
            WaitCore(Timeout.Infinite, cancellationToken);
        }

        public bool Wait(TimeSpan timeout)
        {
            return WaitCore(ValidateTimeSpan(timeout), CancellationToken.None);
        }

        public bool Wait(TimeSpan timeout, CancellationToken cancellationToken)
        {
            return WaitCore(ValidateTimeSpan(timeout), cancellationToken);
        }

        // As in .NET, only the overload with a token rejects a timeout below -1; this one treats it as already elapsed.
        public bool Wait(int millisecondsTimeout)
        {
            return WaitCore(millisecondsTimeout, CancellationToken.None);
        }

        public bool Wait(int millisecondsTimeout, CancellationToken cancellationToken)
        {
            if (millisecondsTimeout < -1)
            {
                throw new ArgumentOutOfRangeException(nameof(millisecondsTimeout), millisecondsTimeout, SR.SemaphoreSlim_Wait_TimeoutWrong);
            }

            return WaitCore(millisecondsTimeout, cancellationToken);
        }

        private static long ValidateTimeSpan(TimeSpan timeout)
        {
            long totalMilliseconds = (long)timeout.TotalMilliseconds;
            if (totalMilliseconds < -1)
            {
                throw new ArgumentOutOfRangeException(nameof(timeout), timeout, SR.SemaphoreSlim_Wait_TimeSpanTimeoutWrong);
            }

            return totalMilliseconds;
        }

        private bool WaitCore(long millisecondsTimeout, CancellationToken cancellationToken)
        {
            CheckDispose();
            cancellationToken.ThrowIfCancellationRequested();

            if (millisecondsTimeout == 0 && m_currentCount == 0)
            {
                return false;
            }

            long startTime = 0;
            if (millisecondsTimeout != Timeout.Infinite && millisecondsTimeout > 0)
            {
                startTime = Environment.TickCount64;
            }

            bool waitSuccessful = false;
            Task<bool> asyncWaitTask = null;
            bool lockTaken = false;

            // A cancellation wakes every blocked waiter; each one checks its own token.
            CancellationTokenRegistration cancellationTokenRegistration = default(CancellationTokenRegistration);
            if (cancellationToken.CanBeCanceled)
            {
                cancellationTokenRegistration = cancellationToken.UnsafeRegister(s_cancellationTokenCanceledEventHandler, this);
            }

            try
            {
                Monitor.Enter(m_lockObj, ref lockTaken);
                m_waitCount++;

                // Asynchronous waiters came first: queue behind them so that the count goes to them in order.
                if (m_asyncHead != null)
                {
                    asyncWaitTask = WaitAsyncCore(millisecondsTimeout, cancellationToken);
                }
                else
                {
                    OperationCanceledException oce = null;

                    if (m_currentCount == 0)
                    {
                        if (millisecondsTimeout == 0)
                        {
                            return false;
                        }

                        try
                        {
                            waitSuccessful = WaitUntilCountOrTimeout(millisecondsTimeout, startTime, cancellationToken);
                        }
                        catch (OperationCanceledException e)
                        {
                            oce = e;
                        }
                    }

                    // A count released together with the cancellation is still taken: the wait succeeded.
                    if (m_currentCount > 0)
                    {
                        waitSuccessful = true;
                        m_currentCount--;
                    }
                    else if (oce != null)
                    {
                        throw oce;
                    }

                    if (m_waitHandle != null && m_currentCount == 0)
                    {
                        m_waitHandle.Reset();
                    }
                }
            }
            finally
            {
                if (lockTaken)
                {
                    m_waitCount--;
                    Monitor.Exit(m_lockObj);
                }

                cancellationTokenRegistration.Dispose();
            }

            return asyncWaitTask != null ? asyncWaitTask.GetAwaiter().GetResult() : waitSuccessful;
        }

        // Called with the lock held; returns with it held.
        private bool WaitUntilCountOrTimeout(long millisecondsTimeout, long startTime, CancellationToken cancellationToken)
        {
            int monitorWaitMilliseconds = Timeout.Infinite;

            while (m_currentCount == 0)
            {
                cancellationToken.ThrowIfCancellationRequested();

                // A timeout above int.MaxValue is waited for in steps of int.MaxValue.
                bool timeoutIsCapped = false;
                if (millisecondsTimeout != Timeout.Infinite)
                {
                    long remainingWaitMilliseconds = TimeoutHelper.UpdateTimeOut(startTime, millisecondsTimeout);
                    if (remainingWaitMilliseconds <= 0)
                    {
                        return false;
                    }

                    if (remainingWaitMilliseconds <= int.MaxValue)
                    {
                        monitorWaitMilliseconds = (int)remainingWaitMilliseconds;
                    }
                    else
                    {
                        timeoutIsCapped = true;
                        monitorWaitMilliseconds = int.MaxValue;
                    }
                }

                bool waitSuccessful = Monitor.Wait(m_lockObj, monitorWaitMilliseconds);

                if (m_countOfWaitersPulsedToWake != 0)
                {
                    --m_countOfWaitersPulsedToWake;
                }

                if (!timeoutIsCapped && !waitSuccessful)
                {
                    return false;
                }
            }

            return true;
        }

        public Task WaitAsync()
        {
            return WaitAsyncCore(Timeout.Infinite, default(CancellationToken));
        }

        public Task WaitAsync(CancellationToken cancellationToken)
        {
            return WaitAsyncCore(Timeout.Infinite, cancellationToken);
        }

        public Task<bool> WaitAsync(int millisecondsTimeout)
        {
            return WaitAsyncCore(millisecondsTimeout, default(CancellationToken));
        }

        public Task<bool> WaitAsync(TimeSpan timeout)
        {
            return WaitAsyncCore(ValidateTimeSpan(timeout), default(CancellationToken));
        }

        public Task<bool> WaitAsync(TimeSpan timeout, CancellationToken cancellationToken)
        {
            return WaitAsyncCore(ValidateTimeSpan(timeout), cancellationToken);
        }

        public Task<bool> WaitAsync(int millisecondsTimeout, CancellationToken cancellationToken)
        {
            if (millisecondsTimeout < -1)
            {
                throw new ArgumentOutOfRangeException(nameof(millisecondsTimeout), millisecondsTimeout, SR.SemaphoreSlim_Wait_TimeoutWrong);
            }

            return WaitAsyncCore(millisecondsTimeout, cancellationToken);
        }

        private Task<bool> WaitAsyncCore(long millisecondsTimeout, CancellationToken cancellationToken)
        {
            CheckDispose();

            if (cancellationToken.IsCancellationRequested)
            {
                return Task.FromCanceled<bool>(cancellationToken);
            }

            lock (m_lockObj)
            {
                if (m_currentCount > 0)
                {
                    --m_currentCount;
                    if (m_waitHandle != null && m_currentCount == 0)
                    {
                        m_waitHandle.Reset();
                    }

                    return Task.FromResult(true);
                }

                if (millisecondsTimeout == 0)
                {
                    return Task.FromResult(false);
                }

                TaskNode asyncWaiter = CreateAndAddAsyncWaiter();
                if (millisecondsTimeout == Timeout.Infinite && !cancellationToken.CanBeCanceled)
                {
                    return asyncWaiter;
                }

                // .NET hands the timeout to Task.WaitAsync, whose range is that of a timer: outside it the returned task
                // faults and the waiter stays queued, so it takes the next released count.
                if (millisecondsTimeout < -1 || millisecondsTimeout > Timer.MaxSupportedTimeout)
                {
                    return Task.FromException<bool>(new ArgumentOutOfRangeException("timeout", SR.Task_InvalidTimerTimeSpan));
                }

                return WaitUntilCountOrTimeoutAsync(asyncWaiter, millisecondsTimeout, cancellationToken);
            }
        }

        private TaskNode CreateAndAddAsyncWaiter()
        {
            TaskNode task = new TaskNode();

            if (m_asyncHead == null)
            {
                m_asyncHead = task;
                m_asyncTail = task;
            }
            else
            {
                m_asyncTail.Next = task;
                task.Prev = m_asyncTail;
                m_asyncTail = task;
            }

            return task;
        }

        // Unlinks task under the lock; false when it was no longer queued (Release completed it).
        private bool RemoveAsyncWaiter(TaskNode task)
        {
            bool wasInList = m_asyncHead == task || task.Prev != null;

            if (task.Next != null)
            {
                task.Next.Prev = task.Prev;
            }
            if (task.Prev != null)
            {
                task.Prev.Next = task.Next;
            }
            if (m_asyncHead == task)
            {
                m_asyncHead = task.Next;
            }
            if (m_asyncTail == task)
            {
                m_asyncTail = task.Prev;
            }

            task.Next = null;
            task.Prev = null;
            return wasInList;
        }

        private async Task<bool> WaitUntilCountOrTimeoutAsync(TaskNode asyncWaiter, long millisecondsTimeout, CancellationToken cancellationToken)
        {
            using (CancellationTokenSource cts = cancellationToken.CanBeCanceled
                ? CancellationTokenSource.CreateLinkedTokenSource(cancellationToken, default(CancellationToken))
                : new CancellationTokenSource())
            {
                Task delay = Task.Delay((uint)millisecondsTimeout, cts.Token);
                Task completed = await Task.WhenAny(asyncWaiter, delay).ConfigureAwait(false);
                if (completed == asyncWaiter)
                {
                    cts.Cancel();
                    return true;
                }
            }

            // The continuation of a cancellation would otherwise run inside CancellationTokenSource.Cancel.
            if (cancellationToken.IsCancellationRequested)
            {
                await default(ThreadPoolYield);
            }

            lock (m_lockObj)
            {
                if (RemoveAsyncWaiter(asyncWaiter))
                {
                    cancellationToken.ThrowIfCancellationRequested();
                    return false;
                }
            }

            // Release completed the waiter after the timeout or the cancellation: the count is taken.
            return await asyncWaiter.ConfigureAwait(false);
        }

        // Resumes an async method on a thread-pool thread, whatever the current context.
        private readonly struct ThreadPoolYield : ICriticalNotifyCompletion
        {
            private static readonly WaitCallback s_run = state => ((Action)state)();

            public ThreadPoolYield GetAwaiter()
            {
                return this;
            }

            public bool IsCompleted => false;

            public void GetResult()
            {
            }

            public void OnCompleted(Action continuation)
            {
                ThreadPool.UnsafeQueueUserWorkItem(s_run, continuation);
            }

            public void UnsafeOnCompleted(Action continuation)
            {
                ThreadPool.UnsafeQueueUserWorkItem(s_run, continuation);
            }
        }

        public int Release()
        {
            return Release(1);
        }

        public int Release(int releaseCount)
        {
            CheckDispose();

            if (releaseCount < 1)
            {
                throw new ArgumentOutOfRangeException(nameof(releaseCount), releaseCount, SR.SemaphoreSlim_Release_CountWrong);
            }

            int returnCount;
            lock (m_lockObj)
            {
                int currentCount = m_currentCount;
                returnCount = currentCount;

                if (m_maxCount - currentCount < releaseCount)
                {
                    throw new SemaphoreFullException();
                }

                currentCount += releaseCount;

                // Wake as many blocked waiters as there is count for, minus those already pulsed and not awake yet.
                int waitCount = m_waitCount;
                int waitersToNotify = Math.Min(currentCount, waitCount) - m_countOfWaitersPulsedToWake;
                if (waitersToNotify > 0)
                {
                    if (waitersToNotify > releaseCount)
                    {
                        waitersToNotify = releaseCount;
                    }

                    m_countOfWaitersPulsedToWake += waitersToNotify;
                    for (int i = 0; i < waitersToNotify; i++)
                    {
                        Monitor.Pulse(m_lockObj);
                    }
                }

                // The count the blocked waiters do not take goes to the asynchronous waiters, oldest first.
                if (m_asyncHead != null)
                {
                    int maxAsyncToRelease = currentCount - waitCount;
                    while (maxAsyncToRelease > 0 && m_asyncHead != null)
                    {
                        --currentCount;
                        --maxAsyncToRelease;

                        TaskNode waiterTask = m_asyncHead;
                        RemoveAsyncWaiter(waiterTask);
                        waiterTask.TrySetResult(true);
                    }
                }

                m_currentCount = currentCount;

                if (m_waitHandle != null && returnCount == 0 && currentCount > 0)
                {
                    m_waitHandle.Set();
                }
            }

            return returnCount;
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
                WaitHandle wh = m_waitHandle;
                if (wh != null)
                {
                    wh.Dispose();
                    m_waitHandle = null;
                }

                m_disposed = true;
                m_asyncHead = null;
                m_asyncTail = null;
            }
        }

        private static void CancellationTokenCanceledEventHandler(object obj)
        {
            SemaphoreSlim semaphore = (SemaphoreSlim)obj;
            lock (semaphore.m_lockObj)
            {
                Monitor.PulseAll(semaphore.m_lockObj);
            }
        }

        private void CheckDispose()
        {
            if (m_disposed)
            {
                throw new ObjectDisposedException(GetType().FullName);
            }
        }
    }
}

namespace System.Threading
{
    // The thread pool: one global FIFO queue and background worker threads. A worker waits on the queue's monitor, ends
    // after IdleTimeoutMs without work while more than the minimum run, and new workers start when work is queued and
    // none is idle, up to the minimum at once and beyond it one by one when the queue makes no progress for
    // StarvationDelayMs (blocked workers, as .NET's starvation detection). The interpreter runs one managed thread at a
    // time, so more workers than the minimum help only work items that block.
    public static class ThreadPool
    {
        private const int IdleTimeoutMs = 20000;
        private const int StarvationDelayMs = 500;
        private const int DefaultMinThreads = 2;
        private const int DefaultMaxThreads = 32767;
        private const int DefaultMaxCompletionPortThreads = 1000;

        private static readonly object s_lock = new object();

        // Ring buffer of the queued items: s_head is the oldest, s_count the number queued.
        private static IThreadPoolWorkItem[] s_queue = new IThreadPoolWorkItem[64];
        private static int s_head;
        private static int s_count;

        private static int s_workerCount;
        private static int s_idleWorkers;
        private static int s_busyWorkers;
        private static long s_dequeued;
        private static long s_dequeuedAtStarvationCheck;
        private static bool s_starvationCheckScheduled;
        private static TimerQueueTimer s_starvationTimer;

        private static int s_minWorkerThreads = DefaultMinThreads;
        private static int s_maxWorkerThreads = DefaultMaxThreads;
        private static int s_minCompletionPortThreads = DefaultMinThreads;
        private static int s_maxCompletionPortThreads = DefaultMaxCompletionPortThreads;

        public static bool QueueUserWorkItem(WaitCallback callBack)
        {
            return QueueUserWorkItem(callBack, null);
        }

        // The work item runs under the ExecutionContext current here; the Unsafe variant does not flow it.
        public static bool QueueUserWorkItem(WaitCallback callBack, object state)
        {
            ArgumentNullException.ThrowIfNull(callBack);
            UnsafeQueueUserWorkItemInternal(new QueueUserWorkItemCallback(callBack, state, ExecutionContext.Capture()));
            return true;
        }

        public static bool UnsafeQueueUserWorkItem(WaitCallback callBack, object state)
        {
            ArgumentNullException.ThrowIfNull(callBack);
            UnsafeQueueUserWorkItemInternal(new QueueUserWorkItemCallback(callBack, state, null));
            return true;
        }

        public static bool SetMaxThreads(int workerThreads, int completionPortThreads)
        {
            lock (s_lock)
            {
                if (workerThreads < s_minWorkerThreads || completionPortThreads < s_minCompletionPortThreads)
                {
                    return false;
                }
                s_maxWorkerThreads = workerThreads;
                s_maxCompletionPortThreads = completionPortThreads;
                return true;
            }
        }

        public static void GetMaxThreads(out int workerThreads, out int completionPortThreads)
        {
            lock (s_lock)
            {
                workerThreads = s_maxWorkerThreads;
                completionPortThreads = s_maxCompletionPortThreads;
            }
        }

        public static bool SetMinThreads(int workerThreads, int completionPortThreads)
        {
            lock (s_lock)
            {
                if (workerThreads < 0 || completionPortThreads < 0 || workerThreads > s_maxWorkerThreads || completionPortThreads > s_maxCompletionPortThreads)
                {
                    return false;
                }
                s_minWorkerThreads = workerThreads;
                s_minCompletionPortThreads = completionPortThreads;
                return true;
            }
        }

        public static void GetMinThreads(out int workerThreads, out int completionPortThreads)
        {
            lock (s_lock)
            {
                workerThreads = s_minWorkerThreads;
                completionPortThreads = s_minCompletionPortThreads;
            }
        }

        // The pool has no I/O completion threads, so all of them are available.
        public static void GetAvailableThreads(out int workerThreads, out int completionPortThreads)
        {
            lock (s_lock)
            {
                workerThreads = Math.Max(0, s_maxWorkerThreads - s_busyWorkers);
                completionPortThreads = s_maxCompletionPortThreads;
            }
        }

        // Throws only when workItem could not be queued; once it is, failures to start a worker or the starvation check are
        // retried later, never reported, so a caller that sees an exception knows the item will not run.
        internal static void UnsafeQueueUserWorkItemInternal(IThreadPoolWorkItem workItem)
        {
            bool startWorker = false;
            lock (s_lock)
            {
                if (s_count == s_queue.Length)
                {
                    IThreadPoolWorkItem[] larger = new IThreadPoolWorkItem[s_queue.Length * 2];
                    for (int i = 0; i < s_count; i++)
                    {
                        larger[i] = s_queue[(s_head + i) % s_queue.Length];
                    }
                    s_queue = larger;
                    s_head = 0;
                }
                s_queue[(s_head + s_count) % s_queue.Length] = workItem;
                s_count++;

                if (s_idleWorkers > 0)
                {
                    Monitor.Pulse(s_lock);
                }
                if (s_count > s_idleWorkers)
                {
                    // More work than idle workers: a new worker up to the minimum (at least one), else the starvation
                    // check decides.
                    if (s_workerCount < Math.Max(1, s_minWorkerThreads) && s_workerCount < s_maxWorkerThreads)
                    {
                        s_workerCount++;
                        startWorker = true;
                    }
                    else
                    {
                        ScheduleStarvationCheck();
                    }
                }
            }

            if (startWorker)
            {
                StartWorker();
            }
        }

        // A worker that cannot be created (out of threads or memory) is retried by the starvation check, as .NET's pool
        // retries thread creation, rather than failing the work item.
        private static void StartWorker()
        {
            try
            {
                Thread worker = new Thread(WorkerLoop);
                worker.IsBackground = true;
                worker.UnsafeStart();
            }
            catch (Exception)
            {
                lock (s_lock)
                {
                    s_workerCount--;
                    if (s_count != 0)
                    {
                        ScheduleStarvationCheck();
                    }
                }
            }
        }

        // Called with s_lock held, after an item is queued, so it never throws: a check that cannot be scheduled (the
        // timer thread cannot start) stays unscheduled and the next queued item or failed worker start tries again.
        private static void ScheduleStarvationCheck()
        {
            if (s_starvationCheckScheduled)
            {
                return;
            }
            s_dequeuedAtStarvationCheck = s_dequeued;
            try
            {
                s_starvationTimer ??= CreateStarvationTimer();
                s_starvationTimer.Change(StarvationDelayMs, Timeout.UnsignedInfinite);
                s_starvationCheckScheduled = true;
            }
            catch (Exception)
            {
            }
        }

        // Creating the callback (ldftn) sits in its own method so that the frequent early return of ScheduleStarvationCheck
        // stays on IronIR, which does not translate ldftn.
        private static TimerQueueTimer CreateStarvationTimer()
        {
            return new TimerQueueTimer(CheckStarvation, null, fireOnTimerThread: true);
        }

        // Runs on the timer thread: when queued work made no progress since the check was scheduled, one more worker.
        private static void CheckStarvation(object state)
        {
            bool startWorker = false;
            lock (s_lock)
            {
                s_starvationCheckScheduled = false;
                if (s_count == 0)
                {
                    return;
                }
                if (s_dequeued == s_dequeuedAtStarvationCheck && s_idleWorkers == 0 && s_workerCount < s_maxWorkerThreads)
                {
                    s_workerCount++;
                    startWorker = true;
                }
                ScheduleStarvationCheck();
            }

            if (startWorker)
            {
                StartWorker();
            }
        }

        // The work items waiting in the queue, oldest first (TaskScheduler.GetScheduledTasks of the default scheduler).
        internal static object[] GetQueuedWorkItems()
        {
            lock (s_lock)
            {
                object[] items = new object[s_count];
                for (int i = 0; i < s_count; i++)
                {
                    items[i] = s_queue[(s_head + i) % s_queue.Length];
                }
                return items;
            }
        }

        private static void WorkerLoop()
        {
            Thread currentThread = Thread.CurrentThread;
            currentThread._isThreadPoolThread = true;
            while (true)
            {
                IThreadPoolWorkItem workItem;
                lock (s_lock)
                {
                    while (s_count == 0)
                    {
                        s_idleWorkers++;
                        bool signaled = Monitor.Wait(s_lock, IdleTimeoutMs);
                        s_idleWorkers--;
                        if (!signaled && s_count == 0 && s_workerCount > s_minWorkerThreads)
                        {
                            s_workerCount--;
                            return;
                        }
                    }

                    workItem = s_queue[s_head];
                    s_queue[s_head] = null;
                    s_head = (s_head + 1) % s_queue.Length;
                    s_count--;
                    s_dequeued++;
                    s_busyWorkers++;
                }

                try
                {
                    // An exception that escapes a work item ends the process, as on .NET.
                    workItem.Execute();

                    // Every work item starts on the default contexts, whatever the previous one left.
                    if (currentThread._executionContext != null || currentThread._synchronizationContext != null)
                    {
                        ExecutionContext.ResetThreadPoolThread(currentThread);
                    }
                }
                finally
                {
                    lock (s_lock)
                    {
                        s_busyWorkers--;
                    }
                }
            }
        }

        private sealed class QueueUserWorkItemCallback : IThreadPoolWorkItem
        {
            private static readonly ContextCallback s_run = state =>
            {
                QueueUserWorkItemCallback item = (QueueUserWorkItemCallback)state;
                item._callback(item._state);
            };

            private readonly WaitCallback _callback;
            private readonly object _state;

            // null when the context did not flow (Unsafe queueing or suppressed flow), and for the default context.
            private readonly ExecutionContext _context;

            internal QueueUserWorkItemCallback(WaitCallback callback, object state, ExecutionContext context)
            {
                _callback = callback;
                _state = state;
                if (context != null && !context.IsDefault)
                {
                    _context = context;
                }
            }

            public void Execute()
            {
                if (_context == null)
                {
                    _callback(_state);
                }
                else
                {
                    ExecutionContext.RunForThreadPoolUnsafe(_context, s_run, this);
                }
            }
        }
    }
}

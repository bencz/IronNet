namespace System.Threading
{
    // The timers of the process, in a min-heap by due time, served by one background thread that sleeps on the queue's
    // monitor until the earliest one is due. A due timer's callback is queued to the thread pool, as in .NET; the pool's
    // own starvation check runs on the timer thread, since the pool may be the thing that is stuck. Times are
    // Environment.TickCount64 milliseconds.
    internal static class TimerQueue
    {
        internal static readonly object s_lock = new object();

        private static TimerQueueTimer[] s_heap = new TimerQueueTimer[16];
        private static int s_count;
        private static bool s_threadStarted;

        // Schedules timer (under s_lock) to fire at dueTicks; wakes the timer thread when it becomes the earliest.
        internal static void Schedule(TimerQueueTimer timer, long dueTicks)
        {
            timer._dueTicks = dueTicks;
            if (timer._heapIndex < 0)
            {
                if (s_count == s_heap.Length)
                {
                    Array.Resize(ref s_heap, s_heap.Length * 2);
                }
                timer._heapIndex = s_count;
                s_heap[s_count++] = timer;
                SiftUp(timer._heapIndex);
            }
            else
            {
                SiftUp(timer._heapIndex);
                SiftDown(timer._heapIndex);
            }

            if (!s_threadStarted)
            {
                // A timer thread that cannot start leaves the timer scheduled and the failure to the caller (Timer,
                // Task.Delay or CancelAfter); the next timer tries again.
                Thread thread = new Thread(TimerThreadLoop);
                thread.IsBackground = true;
                thread.UnsafeStart();
                s_threadStarted = true;
            }
            else if (s_heap[0] == timer)
            {
                Monitor.Pulse(s_lock);
            }
        }

        // Removes timer (under s_lock) when it is scheduled.
        internal static void Remove(TimerQueueTimer timer)
        {
            int index = timer._heapIndex;
            if (index < 0)
            {
                return;
            }

            timer._heapIndex = -1;
            s_count--;
            if (index != s_count)
            {
                TimerQueueTimer last = s_heap[s_count];
                s_heap[index] = last;
                last._heapIndex = index;
                SiftUp(index);
                SiftDown(last._heapIndex);
            }
            s_heap[s_count] = null;
        }

        private static void TimerThreadLoop()
        {
            TimerQueueTimer[] due = new TimerQueueTimer[8];
            while (true)
            {
                int dueCount = 0;
                lock (s_lock)
                {
                    while (dueCount == 0)
                    {
                        if (s_count == 0)
                        {
                            Monitor.Wait(s_lock);
                            continue;
                        }

                        long now = Environment.TickCount64;
                        long wait = s_heap[0]._dueTicks - now;
                        if (wait > 0)
                        {
                            Monitor.Wait(s_lock, (int)Math.Min(wait, int.MaxValue));
                            continue;
                        }

                        while (s_count > 0 && s_heap[0]._dueTicks <= now)
                        {
                            TimerQueueTimer timer = s_heap[0];
                            if (timer._period == Timeout.UnsignedInfinite)
                            {
                                Remove(timer);
                            }
                            else
                            {
                                // A repeating timer keeps its rhythm, or fires 1 ms from now when it cannot keep up.
                                long next = timer._dueTicks + timer._period;
                                Schedule(timer, next > now ? next : now + 1);
                            }

                            if (dueCount == due.Length)
                            {
                                Array.Resize(ref due, due.Length * 2);
                            }
                            due[dueCount++] = timer;
                        }
                    }
                }

                for (int i = 0; i < dueCount; i++)
                {
                    TimerQueueTimer timer = due[i];
                    due[i] = null;
                    if (timer._fireOnTimerThread)
                    {
                        timer.Execute();
                    }
                    else
                    {
                        ThreadPool.UnsafeQueueUserWorkItemInternal(timer);
                    }
                }
            }
        }

        private static void SiftUp(int index)
        {
            TimerQueueTimer timer = s_heap[index];
            while (index > 0)
            {
                int parent = (index - 1) / 2;
                if (s_heap[parent]._dueTicks <= timer._dueTicks)
                {
                    break;
                }
                s_heap[index] = s_heap[parent];
                s_heap[index]._heapIndex = index;
                index = parent;
            }
            s_heap[index] = timer;
            timer._heapIndex = index;
        }

        private static void SiftDown(int index)
        {
            TimerQueueTimer timer = s_heap[index];
            while (true)
            {
                int child = 2 * index + 1;
                if (child >= s_count)
                {
                    break;
                }
                if (child + 1 < s_count && s_heap[child + 1]._dueTicks < s_heap[child]._dueTicks)
                {
                    child++;
                }
                if (s_heap[child]._dueTicks >= timer._dueTicks)
                {
                    break;
                }
                s_heap[index] = s_heap[child];
                s_heap[index]._heapIndex = index;
                index = child;
            }
            s_heap[index] = timer;
            timer._heapIndex = index;
        }
    }

    // One timer of TimerQueue: Timer's state, and the timers of Task.Delay, CancelAfter and the thread pool.
    internal sealed class TimerQueueTimer : IThreadPoolWorkItem
    {
        private static readonly ContextCallback s_run = state =>
        {
            TimerQueueTimer timer = (TimerQueueTimer)state;
            timer._callback(timer._state);
        };

        private readonly TimerCallback _callback;
        private readonly object _state;

        // The ExecutionContext of a Timer, captured when it was created; null when it does not flow or is the default.
        private readonly ExecutionContext _context;
        internal readonly bool _fireOnTimerThread;

        // Guarded by TimerQueue.s_lock.
        internal long _dueTicks;
        internal uint _period = Timeout.UnsignedInfinite;
        internal int _heapIndex = -1;
        private bool _canceled;
        private int _callbacksRunning;
        private WaitHandle _notifyWhenNoCallbacksRunning;

        // A timer that flows its context fires on the thread pool, never on the timer thread.
        internal TimerQueueTimer(TimerCallback callback, object state, bool fireOnTimerThread = false, bool flowExecutionContext = false)
        {
            _callback = callback;
            _state = state;
            _fireOnTimerThread = fireOnTimerThread;
            if (flowExecutionContext && !fireOnTimerThread)
            {
                ExecutionContext context = ExecutionContext.Capture();
                if (context != null && !context.IsDefault)
                {
                    _context = context;
                }
            }
        }

        // dueTime and period in milliseconds; Timeout.UnsignedInfinite as dueTime stops the timer, as period (or 0)
        // makes it fire once. False once the timer is disposed.
        internal bool Change(uint dueTime, uint period)
        {
            lock (TimerQueue.s_lock)
            {
                if (_canceled)
                {
                    return false;
                }

                _period = period == 0 ? Timeout.UnsignedInfinite : period;
                if (dueTime == Timeout.UnsignedInfinite)
                {
                    TimerQueue.Remove(this);
                }
                else
                {
                    TimerQueue.Schedule(this, Environment.TickCount64 + dueTime);
                }
                return true;
            }
        }

        internal void Dispose()
        {
            lock (TimerQueue.s_lock)
            {
                if (!_canceled)
                {
                    _canceled = true;
                    TimerQueue.Remove(this);
                }
            }
        }

        // Disposes the timer and signals toSignal once no callback runs any more; false when already disposed.
        internal bool Dispose(WaitHandle toSignal)
        {
            bool shouldSignal;
            lock (TimerQueue.s_lock)
            {
                if (_canceled)
                {
                    return false;
                }

                _canceled = true;
                _notifyWhenNoCallbacksRunning = toSignal;
                TimerQueue.Remove(this);
                shouldSignal = _callbacksRunning == 0;
            }

            if (shouldSignal)
            {
                SignalNoCallbacksRunning(toSignal);
            }
            return true;
        }

        // Runs the callback unless the timer was disposed after it fell due.
        public void Execute()
        {
            lock (TimerQueue.s_lock)
            {
                if (_canceled)
                {
                    return;
                }
                _callbacksRunning++;
            }

            try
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
            finally
            {
                WaitHandle toSignal = null;
                lock (TimerQueue.s_lock)
                {
                    _callbacksRunning--;
                    if (_canceled && _callbacksRunning == 0)
                    {
                        toSignal = _notifyWhenNoCallbacksRunning;
                    }
                }
                if (toSignal != null)
                {
                    SignalNoCallbacksRunning(toSignal);
                }
            }
        }

        // Only an event can be signaled, as with .NET's wait subsystem on Unix.
        private static void SignalNoCallbacksRunning(WaitHandle toSignal)
        {
            if (toSignal is EventWaitHandle eventWaitHandle)
            {
                eventWaitHandle.Set();
                return;
            }
            throw new InvalidOperationException(SR.InvalidOperation_InvalidHandle);
        }
    }
}

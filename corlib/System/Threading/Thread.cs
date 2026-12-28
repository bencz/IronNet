// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Threading/Thread.cs
// (adapted for IronNet: the culture members and their checks; starting, joining and the thread state are IronNet's,
// over the runtime's threads).

using System.Runtime.CompilerServices;

namespace System.Threading
{
    /// <summary>
    /// Creates and controls a thread
    /// </summary>
    public sealed class Thread
    {
        private ThreadStart _start;
        private ParameterizedThreadStart _paramStart;
        private string _name;
        private int _managedThreadId;
        private bool _started;
        private int _maxStackSize;
        private static int _nextId = 2;

        // The thread's current cultures (CultureInfo.CurrentCulture and CurrentUICulture), kept by the change handlers of
        // the cultures' AsyncLocal values, as .NET's thread-static culture fields; null selects the default.
        internal Globalization.CultureInfo _currentCulture;
        internal Globalization.CultureInfo _currentUICulture;

        // Cultures set on the thread before it starts; they replace the flowed ones when it starts, as .NET's StartHelper.
        private Globalization.CultureInfo _startCulture;
        private Globalization.CultureInfo _startUICulture;

        // The context Start captured (null when its flow was suppressed) and the parameter it was given, read by
        // StartCallback on the new thread.
        private ExecutionContext _startExecutionContext;
        private object _startParameter;

        private static readonly ContextCallback s_threadStartContextCallback = state => ((Thread)state).RunWorker();

        // Debug.IndentLevel, which .NET keeps per thread.
        internal int _debugIndentLevel;

        // The current ExecutionContext (null for the default one) and SynchronizationContext of this thread.
        internal ExecutionContext _executionContext;
        internal SynchronizationContext _synchronizationContext;

        // The task whose delegate runs on this thread (.NET's Task.t_currentTask), read by Task.CurrentId and
        // TaskScheduler.Current.
        internal System.Threading.Tasks.Task _currentTask;

        // Set by the thread pool on its workers.
        internal bool _isThreadPoolThread;

        public Thread(ThreadStart start)
        {
            _start = start ?? throw new ArgumentNullException("start");
            _managedThreadId = _nextId++;
        }

        public Thread(ParameterizedThreadStart start)
        {
            _paramStart = start ?? throw new ArgumentNullException("start");
            _managedThreadId = _nextId++;
        }

        // maxStackSize is in bytes; 0 selects the default stack, and the runtime raises a small nonzero size.
        public Thread(ThreadStart start, int maxStackSize) : this(start)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(maxStackSize);
            _maxStackSize = maxStackSize;
        }

        public Thread(ParameterizedThreadStart start, int maxStackSize) : this(start)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(maxStackSize);
            _maxStackSize = maxStackSize;
        }

        public string Name
        {
            get => _name;
            set => _name = value;
        }

        public int ManagedThreadId => _managedThreadId;

        // Meaningful for the current thread only, as in .NET.
        public ExecutionContext ExecutionContext => ExecutionContext.Capture();

        public Globalization.CultureInfo CurrentCulture
        {
            get
            {
                RequireCurrentThread();
                return Globalization.CultureInfo.CurrentCulture;
            }
            set
            {
                if (this != CurrentThread)
                {
                    _startCulture = ValidateCultureForUnstartedThread(value);
                    return;
                }
                Globalization.CultureInfo.CurrentCulture = value;
            }
        }

        public Globalization.CultureInfo CurrentUICulture
        {
            get
            {
                RequireCurrentThread();
                return Globalization.CultureInfo.CurrentUICulture;
            }
            set
            {
                if (this != CurrentThread)
                {
                    _startUICulture = ValidateCultureForUnstartedThread(value);
                    return;
                }
                Globalization.CultureInfo.CurrentUICulture = value;
            }
        }

        private void RequireCurrentThread()
        {
            if (this != CurrentThread)
            {
                throw new InvalidOperationException(SR.Thread_Operation_RequiresCurrentThread);
            }
        }

        private Globalization.CultureInfo ValidateCultureForUnstartedThread(Globalization.CultureInfo value)
        {
            ArgumentNullException.ThrowIfNull(value);
            if (_started)
            {
                throw new InvalidOperationException(SR.Thread_Operation_RequiresCurrentThread);
            }
            return value;
        }

        public bool IsThreadPoolThread
        {
            get
            {
                ThrowIfDeadState();
                return _isThreadPoolThread;
            }
        }

        public bool IsAlive
        {
            get
            {
                return GetIsAliveInternal();
            }
        }

        // Kept here until Start; afterwards the runtime's thread holds it, so that the process does not wait for a
        // background thread at exit.
        private bool _isBackground;

        public bool IsBackground
        {
            get
            {
                ThrowIfDeadState();
                int state = GetIsBackgroundCore();
                return state < 0 ? _isBackground : state != 0;
            }
            set
            {
                ThrowIfDeadState();
                if (!SetIsBackgroundCore(value))
                {
                    _isBackground = value;
                }
            }
        }

        private void ThrowIfDeadState()
        {
            if (_started && !IsAlive)
            {
                throw new ThreadStateException(SR.ThreadState_Dead_State);
            }
        }

        // The flag of the runtime's thread: 1 or 0, or -1 when the thread has not been started.
        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern int GetIsBackgroundCore();

        // Sets the flag of the runtime's thread; false when the thread has not been started.
        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern bool SetIsBackgroundCore(bool isBackground);

        // The priority relative to Normal, so that the zeroed field of a Thread object the runtime creates without running
        // a constructor (the main thread) reads as Normal.
        private int _priorityFromNormal;

        // Recorded only: the runtime does not pass priorities to the operating system's scheduler.
        public ThreadPriority Priority
        {
            get
            {
                ThrowIfDead();
                return (ThreadPriority)((int)ThreadPriority.Normal + _priorityFromNormal);
            }
            set
            {
                ThrowIfDead();
                if (value < ThreadPriority.Lowest || value > ThreadPriority.Highest)
                {
                    throw new ArgumentOutOfRangeException(null, SR.Argument_InvalidFlag);
                }
                _priorityFromNormal = (int)value - (int)ThreadPriority.Normal;
            }
        }

        private void ThrowIfDead()
        {
            if (_started && !IsAlive)
            {
                throw new ThreadStateException(SR.ThreadState_Dead_Priority);
            }
        }

        public void Start()
        {
            StartCore(null, false);
        }

        public void Start(object parameter)
        {
            if (_paramStart == null)
            {
                throw new InvalidOperationException("A parameter can only be supplied to a ParameterizedThreadStart thread.");
            }

            StartCore(parameter, true);
        }

        // Starts the thread without the current ExecutionContext (.NET's UnsafeStart), for the runtime's own threads, which
        // begin on the default context whatever thread starts them.
        internal void UnsafeStart()
        {
            StartCore(null, false, false);
        }

        internal void UnsafeStart(object parameter)
        {
            StartCore(parameter, true, false);
        }

        private void StartCore(object parameter, bool parameterSupplied)
        {
            StartCore(parameter, parameterSupplied, true);
        }

        private void StartCore(object parameter, bool parameterSupplied, bool captureContext)
        {
            if (_started)
            {
                throw new ThreadStateException("Thread is running or terminated; it cannot restart.");
            }

            _started = true;
            _startExecutionContext = captureContext ? ExecutionContext.Capture() : null;
            _startParameter = parameterSupplied ? parameter : null;
            StartInternal(new ThreadStart(StartCallback), _isBackground, _maxStackSize);
        }

        // The first managed code of the new thread: the start delegate runs under the context Start captured.
        private void StartCallback()
        {
            ExecutionContext context = _startExecutionContext;
            _startExecutionContext = null;
            if (context != null && !context.IsDefault)
            {
                ExecutionContext.RunInternal(context, s_threadStartContextCallback, this);
            }
            else
            {
                RunWorker();
            }
        }

        private void RunWorker()
        {
            if (_startCulture != null)
            {
                Globalization.CultureInfo.CurrentCulture = _startCulture;
                _startCulture = null;
            }
            if (_startUICulture != null)
            {
                Globalization.CultureInfo.CurrentUICulture = _startUICulture;
                _startUICulture = null;
            }

            if (_start != null)
            {
                _start();
            }
            else
            {
                object parameter = _startParameter;
                _startParameter = null;
                _paramStart(parameter);
            }
        }

        public void Join()
        {
            if (!_started)
            {
                throw new ThreadStateException("Thread has not been started.");
            }

            JoinInternal(-1);
        }

        public bool Join(TimeSpan timeout) => Join(Monitor.MillisecondsTimeoutFromTimeSpan(timeout));

        public bool Join(int millisecondsTimeout)
        {
            if (!_started)
            {
                throw new ThreadStateException("Thread has not been started.");
            }
            if (millisecondsTimeout < -1)
            {
                throw new ArgumentOutOfRangeException("millisecondsTimeout");
            }

            return JoinInternal(millisecondsTimeout);
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern void Sleep(int millisecondsTimeout);

        public static void Sleep(TimeSpan timeout)
        {
            Sleep((int)timeout.TotalMilliseconds);
        }

        public static Thread CurrentThread
        {
            get
            {
                return GetCurrentThreadInternal();
            }
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern void StartInternal(Delegate start, bool isBackground, int maxStackSize);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern bool GetIsAliveInternal();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern bool JoinInternal(int millisecondsTimeout);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern Thread GetCurrentThreadInternal();

        public void Abort()
        {
            throw new NotSupportedException("Thread.Abort is not supported");
        }
    }
}

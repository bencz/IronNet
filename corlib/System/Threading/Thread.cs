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
        private static int _nextId = 2;

        // The thread's current cultures (CultureInfo.CurrentCulture and CurrentUICulture); null selects the default.
        internal Globalization.CultureInfo _currentCulture;
        internal Globalization.CultureInfo _currentUICulture;

        // Cultures set on the thread before it starts; they replace the flowed ones when it starts, as .NET's StartHelper.
        private Globalization.CultureInfo _startCulture;
        private Globalization.CultureInfo _startUICulture;

        // Debug.IndentLevel, which .NET keeps per thread.
        internal int _debugIndentLevel;

        internal SynchronizationContext SynchronizationContext { get; set; }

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

        public string Name
        {
            get => _name;
            set => _name = value;
        }

        public int ManagedThreadId => _managedThreadId;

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

        private void StartCore(object parameter, bool parameterSupplied)
        {
            if (_started)
            {
                throw new ThreadStateException("Thread is running or terminated; it cannot restart.");
            }

            Delegate start = _start != null ? (Delegate)_start : _paramStart;
            bool hasParameter = _paramStart != null;
            _started = true;
            FlowedCultures.Capture().ApplyTo(this);
            if (_startCulture != null)
            {
                _currentCulture = _startCulture;
            }
            if (_startUICulture != null)
            {
                _currentUICulture = _startUICulture;
            }
            StartInternal(start, hasParameter && parameterSupplied ? parameter : null, hasParameter, _isBackground);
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
        private extern void StartInternal(Delegate start, object parameter, bool hasParameter, bool isBackground);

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

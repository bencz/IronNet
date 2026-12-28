// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Threading/Tasks/TaskScheduler.cs (UnobservedTaskExceptionEventArgs)

namespace System.Threading.Tasks
{
    public class UnobservedTaskExceptionEventArgs : EventArgs
    {
        private readonly AggregateException m_exception;
        internal bool m_observed;

        public UnobservedTaskExceptionEventArgs(AggregateException exception)
        {
            m_exception = exception;
        }

        public void SetObserved()
        {
            m_observed = true;
        }

        public bool Observed => m_observed;

        public AggregateException Exception => m_exception;
    }
}

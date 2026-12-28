// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Threading/Tasks/TaskExceptionHolder.cs
// (adapted for IronNet: it keeps the exceptions themselves instead of ExceptionDispatchInfo objects, as the runtime
// records no stack traces to preserve).

using System.Collections.Generic;

namespace System.Threading.Tasks
{
    // The exceptions of a faulted task, or the OperationCanceledException of a canceled one. Until one of them is
    // observed (Exception, Wait, Result, an await), its finalizer raises TaskScheduler.UnobservedTaskException.
    internal sealed class TaskExceptionHolder
    {
        private readonly Task m_task;
        private volatile List<Exception> m_faultExceptions;
        private OperationCanceledException m_cancellationException;
        private volatile bool m_isHandled;

        internal TaskExceptionHolder(Task task)
        {
            m_task = task;
        }

        ~TaskExceptionHolder()
        {
            if (m_faultExceptions != null && !m_isHandled)
            {
                AggregateException exceptionToThrow = new AggregateException(SR.TaskExceptionHolder_UnhandledException, m_faultExceptions);
                UnobservedTaskExceptionEventArgs ueea = new UnobservedTaskExceptionEventArgs(exceptionToThrow);
                TaskScheduler.PublishUnobservedTaskException(m_task, ueea);
            }
        }

        internal bool ContainsFaultList => m_faultExceptions != null;

        // exceptionObject is an Exception or an IEnumerable<Exception>.
        internal void Add(object exceptionObject, bool representsCancellation)
        {
            if (representsCancellation)
            {
                m_cancellationException = (OperationCanceledException)exceptionObject;
                MarkAsHandled(false);
            }
            else
            {
                AddFaultException(exceptionObject);
            }
        }

        private void AddFaultException(object exceptionObject)
        {
            List<Exception> exceptions = m_faultExceptions;
            if (exceptions == null)
            {
                exceptions = new List<Exception>(1);
                m_faultExceptions = exceptions;
            }

            if (exceptionObject is Exception exception)
            {
                exceptions.Add(exception);
            }
            else if (exceptionObject is IEnumerable<Exception> exceptionCollection)
            {
                exceptions.AddRange(exceptionCollection);
            }
            else
            {
                throw new ArgumentException(SR.TaskExceptionHolder_UnknownExceptionType, nameof(exceptionObject));
            }

            if (exceptions.Count > 0)
            {
                MarkAsUnhandled();
            }
        }

        private void MarkAsUnhandled()
        {
            if (m_isHandled)
            {
                GC.ReRegisterForFinalize(this);
                m_isHandled = false;
            }
        }

        internal void MarkAsHandled(bool calledFromFinalizer)
        {
            if (!m_isHandled)
            {
                if (!calledFromFinalizer)
                {
                    GC.SuppressFinalize(this);
                }

                m_isHandled = true;
            }
        }

        internal AggregateException CreateExceptionObject(bool calledFromFinalizer, Exception includeThisException)
        {
            List<Exception> exceptions = m_faultExceptions;
            MarkAsHandled(calledFromFinalizer);
            if (includeThisException == null)
            {
                return new AggregateException(exceptions);
            }

            Exception[] combinedExceptions = new Exception[exceptions.Count + 1];
            for (int i = 0; i < combinedExceptions.Length - 1; i++)
            {
                combinedExceptions[i] = exceptions[i];
            }
            combinedExceptions[combinedExceptions.Length - 1] = includeThisException;
            return new AggregateException(combinedExceptions);
        }

        internal List<Exception> GetExceptions()
        {
            List<Exception> exceptions = m_faultExceptions;
            MarkAsHandled(false);
            return exceptions;
        }

        internal OperationCanceledException GetCancellationException()
        {
            return m_cancellationException;
        }
    }
}

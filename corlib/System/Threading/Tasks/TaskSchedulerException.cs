// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Threading/Tasks/TaskSchedulerException.cs
// (adapted for IronNet: serialization is left out).

namespace System.Threading.Tasks
{
    // An exception for task schedulers.
    public class TaskSchedulerException : Exception
    {
        public TaskSchedulerException() : base(SR.TaskSchedulerException_ctor_DefaultMessage)
        {
        }

        public TaskSchedulerException(string message) : base(message ?? SR.TaskSchedulerException_ctor_DefaultMessage)
        {
        }

        public TaskSchedulerException(Exception innerException)
            : base(SR.TaskSchedulerException_ctor_DefaultMessage, innerException)
        {
        }

        public TaskSchedulerException(string message, Exception innerException) : base(message ?? SR.TaskSchedulerException_ctor_DefaultMessage, innerException)
        {
        }
    }
}

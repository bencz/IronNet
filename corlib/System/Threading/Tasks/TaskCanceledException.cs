// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0,
// src/libraries/System.Private.CoreLib/src/System/Threading/Tasks/TaskCanceledException.cs (adapted for IronNet).

namespace System.Threading.Tasks
{
    public class TaskCanceledException : OperationCanceledException
    {
        private readonly Task _canceledTask;

        public TaskCanceledException()
            : base(SR.TaskCanceledException_ctor_DefaultMessage)
        {
        }

        public TaskCanceledException(string message)
            : base(message ?? SR.TaskCanceledException_ctor_DefaultMessage)
        {
        }

        public TaskCanceledException(string message, Exception innerException)
            : base(message ?? SR.TaskCanceledException_ctor_DefaultMessage, innerException)
        {
        }

        public TaskCanceledException(string message, Exception innerException, CancellationToken token)
            : base(message ?? SR.TaskCanceledException_ctor_DefaultMessage, innerException, token)
        {
        }

        public TaskCanceledException(Task task)
            : base(SR.TaskCanceledException_ctor_DefaultMessage, task != null ? task.CancellationToken : CancellationToken.None)
        {
            _canceledTask = task;
        }

        public Task Task => _canceledTask;
    }
}

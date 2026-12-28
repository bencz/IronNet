// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Threading/Tasks/TaskExtensions.cs

namespace System.Threading.Tasks
{
    public static class TaskExtensions
    {
        // A task that already ran to completion gives its inner task itself, or a canceled task for a null one, as the
        // promise would.
        public static Task Unwrap(this Task<Task> task)
        {
            ArgumentNullException.ThrowIfNull(task);

            return !task.IsCompletedSuccessfully ? new UnwrapPromise<VoidTaskResult>(task, false) :
                task.Result ??
                Task.FromCanceled(new CancellationToken(true));
        }

        public static Task<TResult> Unwrap<TResult>(this Task<Task<TResult>> task)
        {
            ArgumentNullException.ThrowIfNull(task);

            return !task.IsCompletedSuccessfully ? new UnwrapPromise<TResult>(task, false) :
                task.Result ??
                Task.FromCanceled<TResult>(new CancellationToken(true));
        }
    }
}

// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Threading/Tasks/ThreadPoolTaskScheduler.cs
// (adapted for IronNet: the thread pool has one global queue and no thread-local ones, so a queued task cannot be taken
// back, which .NET also cannot do for a task in its global queue).

using System.Collections.Generic;

namespace System.Threading.Tasks
{
    // TaskScheduler.Default: tasks run on the thread pool, a LongRunning one on a thread of its own.
    internal sealed class ThreadPoolTaskScheduler : TaskScheduler
    {
        private static readonly ParameterizedThreadStart s_longRunningThreadWork = s => ((Task)s).ExecuteEntryUnsafe();

        internal ThreadPoolTaskScheduler()
        {
            _ = Id;
        }

        protected internal override void QueueTask(Task task)
        {
            TaskCreationOptions options = task.Options;
            if ((options & TaskCreationOptions.LongRunning) != 0)
            {
                Thread thread = new Thread(s_longRunningThreadWork);
                thread.IsBackground = true;
                thread.Name = ".NET Long Running Task";
                thread.UnsafeStart(task);
            }
            else
            {
                ThreadPool.UnsafeQueueUserWorkItemInternal(task);
            }
        }

        protected override bool TryExecuteTaskInline(Task task, bool taskWasPreviouslyQueued)
        {
            if (taskWasPreviouslyQueued)
            {
                return false;
            }

            task.ExecuteEntryUnsafe();
            return true;
        }

        protected override IEnumerable<Task> GetScheduledTasks()
        {
            List<Task> tasks = new List<Task>();
            foreach (object workItem in ThreadPool.GetQueuedWorkItems())
            {
                if (workItem is Task task)
                {
                    tasks.Add(task);
                }
            }

            return tasks;
        }
    }
}

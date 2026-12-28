// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Threading/Tasks/TaskScheduler.cs
// (adapted for IronNet: no event tracing or debugger support).

using System.Collections.Generic;
using System.Runtime.CompilerServices;

namespace System.Threading.Tasks
{
    public abstract class TaskScheduler
    {
        private static readonly TaskScheduler s_defaultTaskScheduler = new ThreadPoolTaskScheduler();
        internal static int s_taskSchedulerIdCounter;
        private volatile int m_taskSchedulerId;

        protected TaskScheduler()
        {
        }

        protected internal abstract void QueueTask(Task task);

        protected abstract bool TryExecuteTaskInline(Task task, bool taskWasPreviouslyQueued);

        protected abstract IEnumerable<Task> GetScheduledTasks();

        public virtual int MaximumConcurrencyLevel => int.MaxValue;

        // Runs task on this thread when its scheduler agrees, as .NET does before a wait or for an ExecuteSynchronously
        // continuation; false when it has to be queued.
        internal bool TryRunInline(Task task, bool taskWasPreviouslyQueued)
        {
            TaskScheduler ets = task.ExecutingTaskScheduler;
            if (ets != this && ets != null)
            {
                return ets.TryRunInline(task, taskWasPreviouslyQueued);
            }

            if (ets == null || task.m_action == null || task.IsDelegateInvoked || task.IsCanceled || !RuntimeHelpers.TryEnsureSufficientExecutionStack())
            {
                return false;
            }

            bool inlined = TryExecuteTaskInline(task, taskWasPreviouslyQueued);
            if (inlined && !(task.IsDelegateInvoked || task.IsCanceled))
            {
                throw new InvalidOperationException(SR.TaskScheduler_InconsistentStateAfterTryExecuteTaskInline);
            }

            return inlined;
        }

        protected internal virtual bool TryDequeue(Task task)
        {
            return false;
        }

        internal void InternalQueueTask(Task task)
        {
            QueueTask(task);
        }

        public static TaskScheduler Default => s_defaultTaskScheduler;

        public static TaskScheduler Current => InternalCurrent ?? Default;

        // The scheduler of the task running on this thread, unless it hides it; null outside a task.
        internal static TaskScheduler InternalCurrent
        {
            get
            {
                Task currentTask = Task.InternalCurrent;
                return currentTask != null && (currentTask.CreationOptions & TaskCreationOptions.HideScheduler) == 0 ? currentTask.ExecutingTaskScheduler : null;
            }
        }

        public static TaskScheduler FromCurrentSynchronizationContext()
        {
            return new SynchronizationContextTaskScheduler();
        }

        public int Id
        {
            get
            {
                int id = m_taskSchedulerId;
                if (id == 0)
                {
                    int newId;
                    do
                    {
                        newId = Interlocked.Increment(ref s_taskSchedulerIdCounter);
                    }
                    while (newId == 0);

                    Interlocked.CompareExchange(ref m_taskSchedulerId, newId, 0);
                    id = m_taskSchedulerId;
                }

                return id;
            }
        }

        protected bool TryExecuteTask(Task task)
        {
            if (task.ExecutingTaskScheduler != this)
            {
                throw new InvalidOperationException(SR.TaskScheduler_ExecuteTask_WrongTaskScheduler);
            }

            return task.ExecuteEntry();
        }

        public static event EventHandler<UnobservedTaskExceptionEventArgs> UnobservedTaskException;

        internal static void PublishUnobservedTaskException(object sender, UnobservedTaskExceptionEventArgs ueea)
        {
            UnobservedTaskException?.Invoke(sender, ueea);
        }
    }
}

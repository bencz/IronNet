// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Threading/Tasks/TaskScheduler.cs
// (SynchronizationContextTaskScheduler).

using System.Collections.Generic;

namespace System.Threading.Tasks
{
    // The scheduler of TaskScheduler.FromCurrentSynchronizationContext: posts each task to the context.
    internal sealed class SynchronizationContextTaskScheduler : TaskScheduler
    {
        private static readonly SendOrPostCallback s_postCallback = s => ((Task)s).ExecuteEntry();

        private readonly SynchronizationContext m_synchronizationContext;

        internal SynchronizationContextTaskScheduler()
        {
            m_synchronizationContext = SynchronizationContext.Current ?? throw new InvalidOperationException(SR.TaskScheduler_FromCurrentSynchronizationContext_NoCurrent);
        }

        protected internal override void QueueTask(Task task)
        {
            m_synchronizationContext.Post(s_postCallback, task);
        }

        protected override bool TryExecuteTaskInline(Task task, bool taskWasPreviouslyQueued)
        {
            if (SynchronizationContext.Current == m_synchronizationContext)
            {
                return TryExecuteTask(task);
            }

            return false;
        }

        protected override IEnumerable<Task> GetScheduledTasks()
        {
            return null;
        }

        public override int MaximumConcurrencyLevel => 1;
    }
}

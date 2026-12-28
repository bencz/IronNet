// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Threading/Tasks/TaskContinuation.cs
// (adapted for IronNet: no event tracing or debugger support; an await continuation is an AsyncContinuation, so the
// AwaitTaskContinuation classes are not here).

namespace System.Threading.Tasks
{
    // The task of Task.ContinueWith(Action<Task>) and ContinueWith(Action<Task, object>).
    internal sealed class ContinuationTaskFromTask : Task
    {
        private Task m_antecedent;

        public ContinuationTaskFromTask(Task antecedent, Delegate action, object state, TaskCreationOptions creationOptions, InternalTaskOptions internalOptions)
            : base(action, state, InternalCurrentIfAttached(creationOptions), default(CancellationToken), creationOptions, internalOptions, null)
        {
            m_antecedent = antecedent;
        }

        // The antecedent is dropped first, so that a long chain of continuations does not stay reachable.
        internal override void InnerInvoke()
        {
            Task antecedent = m_antecedent;
            m_antecedent = null;

            if (m_action is Action<Task> action)
            {
                action(antecedent);
                return;
            }

            if (m_action is Action<Task, object> actionWithState)
            {
                actionWithState(antecedent, m_stateObject);
            }
        }
    }

    // The task of Task.ContinueWith(Func<Task, TResult>) and ContinueWith(Func<Task, object, TResult>).
    internal sealed class ContinuationResultTaskFromTask<TResult> : Task<TResult>
    {
        private Task m_antecedent;

        public ContinuationResultTaskFromTask(Task antecedent, Delegate function, object state, TaskCreationOptions creationOptions, InternalTaskOptions internalOptions)
            : base(function, state, InternalCurrentIfAttached(creationOptions), default(CancellationToken), creationOptions, internalOptions, null)
        {
            m_antecedent = antecedent;
        }

        internal override void InnerInvoke()
        {
            Task antecedent = m_antecedent;
            m_antecedent = null;

            if (m_action is Func<Task, TResult> func)
            {
                m_result = func(antecedent);
                return;
            }

            if (m_action is Func<Task, object, TResult> funcWithState)
            {
                m_result = funcWithState(antecedent, m_stateObject);
            }
        }
    }

    // The task of Task<TAntecedentResult>.ContinueWith(Action<Task<TAntecedentResult>>) and its overload with state.
    internal sealed class ContinuationTaskFromResultTask<TAntecedentResult> : Task
    {
        private Task<TAntecedentResult> m_antecedent;

        public ContinuationTaskFromResultTask(Task<TAntecedentResult> antecedent, Delegate action, object state, TaskCreationOptions creationOptions, InternalTaskOptions internalOptions)
            : base(action, state, InternalCurrentIfAttached(creationOptions), default(CancellationToken), creationOptions, internalOptions, null)
        {
            m_antecedent = antecedent;
        }

        internal override void InnerInvoke()
        {
            Task<TAntecedentResult> antecedent = m_antecedent;
            m_antecedent = null;

            if (m_action is Action<Task<TAntecedentResult>> action)
            {
                action(antecedent);
                return;
            }

            if (m_action is Action<Task<TAntecedentResult>, object> actionWithState)
            {
                actionWithState(antecedent, m_stateObject);
            }
        }
    }

    // The task of Task<TAntecedentResult>.ContinueWith(Func<Task<TAntecedentResult>, TResult>) and its overload with state.
    internal sealed class ContinuationResultTaskFromResultTask<TAntecedentResult, TResult> : Task<TResult>
    {
        private Task<TAntecedentResult> m_antecedent;

        public ContinuationResultTaskFromResultTask(Task<TAntecedentResult> antecedent, Delegate function, object state, TaskCreationOptions creationOptions, InternalTaskOptions internalOptions)
            : base(function, state, InternalCurrentIfAttached(creationOptions), default(CancellationToken), creationOptions, internalOptions, null)
        {
            m_antecedent = antecedent;
        }

        internal override void InnerInvoke()
        {
            Task<TAntecedentResult> antecedent = m_antecedent;
            m_antecedent = null;

            if (m_action is Func<Task<TAntecedentResult>, TResult> func)
            {
                m_result = func(antecedent);
                return;
            }

            if (m_action is Func<Task<TAntecedentResult>, object, TResult> funcWithState)
            {
                m_result = funcWithState(antecedent, m_stateObject);
            }
        }
    }

    internal abstract class TaskContinuation
    {
        internal abstract void Run(Task completedTask, bool canInlineContinuationTask);

        // Runs task here when its scheduler allows it, else queues it; a scheduler failure faults the task.
        internal static void InlineIfPossibleOrElseQueue(Task task, bool needsProtection)
        {
            if (needsProtection)
            {
                if (!task.MarkStarted())
                {
                    return;
                }
            }
            else
            {
                task.m_stateFlags |= (int)Task.TaskStateFlags.Started;
            }

            try
            {
                if (!task.m_taskScheduler.TryRunInline(task, false))
                {
                    task.m_taskScheduler.InternalQueueTask(task);
                }
            }
            catch (Exception e)
            {
                TaskSchedulerException tse = new TaskSchedulerException(e);
                task.AddException(tse);
                task.Finish(false);
            }
        }
    }

    // A ContinueWith task waiting for its antecedent: started on its scheduler when the antecedent completed the way its
    // options allow, canceled otherwise.
    internal sealed class ContinueWithTaskContinuation : TaskContinuation
    {
        internal Task m_task;
        internal readonly TaskContinuationOptions m_options;
        private readonly TaskScheduler m_taskScheduler;

        internal ContinueWithTaskContinuation(Task task, TaskContinuationOptions options, TaskScheduler scheduler)
        {
            m_task = task;
            m_options = options;
            m_taskScheduler = scheduler;
        }

        internal override void Run(Task completedTask, bool canInlineContinuationTask)
        {
            Task continuationTask = m_task;
            m_task = null;

            TaskContinuationOptions options = m_options;
            bool isRightKind = completedTask.IsCompletedSuccessfully
                ? (options & TaskContinuationOptions.NotOnRanToCompletion) == 0
                : (completedTask.IsCanceled
                    ? (options & TaskContinuationOptions.NotOnCanceled) == 0
                    : (options & TaskContinuationOptions.NotOnFaulted) == 0);

            if (isRightKind)
            {
                continuationTask.m_taskScheduler = m_taskScheduler;

                if (canInlineContinuationTask && (options & TaskContinuationOptions.ExecuteSynchronously) != 0)
                {
                    InlineIfPossibleOrElseQueue(continuationTask, true);
                }
                else
                {
                    try
                    {
                        continuationTask.ScheduleAndStart(true);
                    }
                    catch (TaskSchedulerException)
                    {
                        // ScheduleAndStart already faulted the task.
                    }
                }
            }
            else
            {
                // Without a token nothing else can complete the continuation concurrently.
                Task.ContingentProperties cp = continuationTask.m_contingentProperties;
                if (cp == null || cp.m_cancellationToken == default(CancellationToken))
                {
                    continuationTask.InternalCancelContinueWithInitialState();
                }
                else
                {
                    continuationTask.InternalCancel();
                }
            }
        }
    }
}

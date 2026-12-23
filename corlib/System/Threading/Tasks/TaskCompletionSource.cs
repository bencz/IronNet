using System.Collections.Generic;
using System.Runtime.CompilerServices;

namespace System.Threading.Tasks
{
    public class TaskCompletionSource<TResult>
    {
        private readonly Task<TResult> _task;

        public TaskCompletionSource()
        {
            _task = new Task<TResult>(true);
        }

        public TaskCompletionSource(object state)
        {
            _task = new Task<TResult>(true, state);
        }

        public TaskCompletionSource(TaskCreationOptions creationOptions)
        {
            ValidateCreationOptions(creationOptions);
            _task = new Task<TResult>(true);
            _task.SetContinuationOptions(creationOptions);
        }

        public TaskCompletionSource(object state, TaskCreationOptions creationOptions)
        {
            ValidateCreationOptions(creationOptions);
            _task = new Task<TResult>(true, state);
            _task.SetContinuationOptions(creationOptions);
        }

        public Task<TResult> Task => _task;

        public void SetResult(TResult result)
        {
            if (!TrySetResult(result))
            {
                throw new InvalidOperationException("The task is already in a final state.");
            }
        }

        public bool TrySetResult(TResult result)
        {
            return _task.TrySetResult(result);
        }

        public void SetException(Exception exception)
        {
            if (!TrySetException(exception))
            {
                throw new InvalidOperationException("The task is already in a final state.");
            }
        }

        public bool TrySetException(Exception exception)
        {
            return _task.TrySetException(exception);
        }

        public void SetException(IEnumerable<Exception> exceptions)
        {
            if (!TrySetException(exceptions))
            {
                throw new InvalidOperationException("The task is already in a final state.");
            }
        }

        public bool TrySetException(IEnumerable<Exception> exceptions)
        {
            return _task.TrySetExceptions(CopyExceptions(exceptions));
        }

        public void SetCanceled()
        {
            SetCanceled(CancellationToken.None);
        }

        public void SetCanceled(CancellationToken cancellationToken)
        {
            if (!TrySetCanceled(cancellationToken))
            {
                throw new InvalidOperationException("The task is already in a final state.");
            }
        }

        public bool TrySetCanceled()
        {
            return TrySetCanceled(CancellationToken.None);
        }

        public bool TrySetCanceled(CancellationToken cancellationToken)
        {
            return _task.TrySetCanceled(cancellationToken);
        }

        private static void ValidateCreationOptions(TaskCreationOptions creationOptions)
        {
            // The options a promise accepts in .NET; AttachedToParent has no effect without parent tasks.
            if ((creationOptions & ~(TaskCreationOptions.AttachedToParent | TaskCreationOptions.RunContinuationsAsynchronously)) != 0)
            {
                throw new ArgumentOutOfRangeException("creationOptions");
            }
        }

        private static Exception[] CopyExceptions(IEnumerable<Exception> exceptions)
        {
            if (exceptions == null)
            {
                throw new ArgumentNullException("exceptions");
            }

            List<Exception> copy = new List<Exception>();
            foreach (Exception exception in exceptions)
            {
                if (exception == null)
                {
                    throw new ArgumentException("The exceptions collection contains a null exception.");
                }

                copy.Add(exception);
            }

            if (copy.Count == 0)
            {
                throw new ArgumentException("The exceptions collection must contain at least one exception.");
            }

            return copy.ToArray();
        }
    }
}

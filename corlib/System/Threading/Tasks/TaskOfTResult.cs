using System.Collections.Generic;
using System.Runtime.CompilerServices;

namespace System.Threading.Tasks
{
    public class Task<TResult> : Task
    {
        private readonly Func<TResult> _function;
        private TResult _result;

        public Task(Func<TResult> function) : this(function, CancellationToken.None)
        {
        }

        public Task(Func<TResult> function, CancellationToken cancellationToken) : base(() => { }, cancellationToken)
        {
            if (function == null)
            {
                throw new ArgumentNullException("function");
            }

            _function = function;
        }

        internal Task(bool promiseStyle) : this(promiseStyle, null)
        {
        }

        internal Task(bool promiseStyle, object asyncState) : base(promiseStyle, asyncState)
        {
        }

        // A task that ran to completion with result when it was created (TaskCache).
        internal Task(bool cacheable, TResult result) : base(cacheable, TaskStatus.RanToCompletion)
        {
            _result = result;
        }

        // Result and Wait report a failure as an AggregateException; awaiting rethrows the first exception.
        public TResult Result
        {
            get
            {
                if (!IsCompletedSuccessfully)
                {
                    WaitForResult();
                }
                return _result;
            }
        }

        public new TaskAwaiter<TResult> GetAwaiter()
        {
            return new TaskAwaiter<TResult>(this);
        }

        public new ConfiguredTaskAwaitable<TResult> ConfigureAwait(bool continueOnCapturedContext)
        {
            return new ConfiguredTaskAwaitable<TResult>(this, continueOnCapturedContext);
        }

        public Task ContinueWith(Action<Task<TResult>> continuationAction)
        {
            if (continuationAction == null)
            {
                throw new ArgumentNullException("continuationAction");
            }

            return base.ContinueWith(ignored => continuationAction(this));
        }

        public Task<TNewResult> ContinueWith<TNewResult>(Func<Task<TResult>, TNewResult> continuationFunction)
        {
            if (continuationFunction == null)
            {
                throw new ArgumentNullException("continuationFunction");
            }

            return base.ContinueWith(ignored => continuationFunction(this));
        }

        internal bool TrySetResult(TResult result)
        {
            if (!TryReserveCompletion())
            {
                return false;
            }

            _result = result;
            CompleteReserved(TaskStatus.RanToCompletion, null, CancellationToken.None);
            return true;
        }

        internal TResult GetResultValue()
        {
            if (!IsCompletedSuccessfully)
            {
                GetResultForAwaiter();
            }
            return _result;
        }

        protected override void Execute()
        {
            _result = _function();
        }
    }
}

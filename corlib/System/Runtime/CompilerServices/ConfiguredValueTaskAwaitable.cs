using System.Collections.Generic;
using System.Runtime.CompilerServices;
using System.Threading.Tasks;

namespace System.Runtime.CompilerServices
{
    public struct ConfiguredValueTaskAwaitable
    {
        private readonly ValueTask _value;
        private readonly bool _continueOnCapturedContext;

        internal ConfiguredValueTaskAwaitable(ValueTask value, bool continueOnCapturedContext)
        {
            _value = value;
            _continueOnCapturedContext = continueOnCapturedContext;
        }

        public ConfiguredValueTaskAwaiter GetAwaiter()
        {
            return new ConfiguredValueTaskAwaiter(_value, _continueOnCapturedContext);
        }

        public struct ConfiguredValueTaskAwaiter : ICriticalNotifyCompletion
        {
            private readonly ValueTask _value;
            private readonly bool _continueOnCapturedContext;

            internal ConfiguredValueTaskAwaiter(ValueTask value, bool continueOnCapturedContext)
            {
                _value = value;
                _continueOnCapturedContext = continueOnCapturedContext;
            }

            public bool IsCompleted => _value.IsCompleted;

            public void GetResult()
            {
                _value.GetResultForAwaiter();
            }

            public void OnCompleted(Action continuation)
            {
                _value.OnCompleted(continuation, _continueOnCapturedContext, true);
            }

            public void UnsafeOnCompleted(Action continuation)
            {
                _value.OnCompleted(continuation, _continueOnCapturedContext, false);
            }
        }
    }

    public struct ConfiguredValueTaskAwaitable<TResult>
    {
        private readonly ValueTask<TResult> _value;
        private readonly bool _continueOnCapturedContext;

        internal ConfiguredValueTaskAwaitable(ValueTask<TResult> value, bool continueOnCapturedContext)
        {
            _value = value;
            _continueOnCapturedContext = continueOnCapturedContext;
        }

        public ConfiguredValueTaskAwaiter GetAwaiter()
        {
            return new ConfiguredValueTaskAwaiter(_value, _continueOnCapturedContext);
        }

        public struct ConfiguredValueTaskAwaiter : ICriticalNotifyCompletion
        {
            private readonly ValueTask<TResult> _value;
            private readonly bool _continueOnCapturedContext;

            internal ConfiguredValueTaskAwaiter(ValueTask<TResult> value, bool continueOnCapturedContext)
            {
                _value = value;
                _continueOnCapturedContext = continueOnCapturedContext;
            }

            public bool IsCompleted => _value.IsCompleted;

            public TResult GetResult()
            {
                return _value.GetResultForAwaiter();
            }

            public void OnCompleted(Action continuation)
            {
                _value.OnCompleted(continuation, _continueOnCapturedContext, true);
            }

            public void UnsafeOnCompleted(Action continuation)
            {
                _value.OnCompleted(continuation, _continueOnCapturedContext, false);
            }
        }
    }
}

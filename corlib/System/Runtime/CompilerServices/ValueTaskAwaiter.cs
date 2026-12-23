using System.Threading;
using System.Threading.Tasks;

namespace System.Runtime.CompilerServices
{
    public struct ValueTaskAwaiter : ICriticalNotifyCompletion
    {
        private readonly ValueTask _value;

        internal ValueTaskAwaiter(ValueTask value)
        {
            _value = value;
        }

        public bool IsCompleted => _value.IsCompleted;

        public void GetResult()
        {
            _value.GetResultForAwaiter();
        }

        public void OnCompleted(Action continuation)
        {
            _value.OnCompleted(continuation, true, true);
        }

        public void UnsafeOnCompleted(Action continuation)
        {
            _value.OnCompleted(continuation, true, false);
        }
    }

    public struct ValueTaskAwaiter<TResult> : ICriticalNotifyCompletion
    {
        private readonly ValueTask<TResult> _value;

        internal ValueTaskAwaiter(ValueTask<TResult> value)
        {
            _value = value;
        }

        public bool IsCompleted => _value.IsCompleted;

        public TResult GetResult()
        {
            return _value.GetResultForAwaiter();
        }

        public void OnCompleted(Action continuation)
        {
            _value.OnCompleted(continuation, true, true);
        }

        public void UnsafeOnCompleted(Action continuation)
        {
            _value.OnCompleted(continuation, true, false);
        }
    }
}

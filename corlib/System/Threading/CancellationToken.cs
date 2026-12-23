using System.Collections.Generic;

namespace System.Threading
{
    public struct CancellationToken : IEquatable<CancellationToken>
    {
        private readonly CancellationTokenSource _source;

        internal CancellationToken(CancellationTokenSource source)
        {
            _source = source;
        }

        public CancellationToken(bool canceled)
        {
            _source = canceled ? CancellationTokenSource.CanceledSource : null;
        }

        public static CancellationToken None => default(CancellationToken);
        public bool CanBeCanceled => _source != null;
        public bool IsCancellationRequested => _source != null && _source.IsCancellationRequested;
        public WaitHandle WaitHandle => _source == null ? CancellationTokenSource.NeverCanceledEvent : _source.WaitHandle;

        public CancellationTokenRegistration Register(Action callback)
        {
            if (callback == null)
            {
                throw new ArgumentNullException("callback");
            }

            return Register(
                state => ((Action)state)(),
                callback);
        }

        public CancellationTokenRegistration Register(Action<object> callback, object state)
        {
            if (callback == null)
            {
                throw new ArgumentNullException("callback");
            }
            if (_source == null)
            {
                return default(CancellationTokenRegistration);
            }

            return _source.Register(callback, state);
        }

        public void ThrowIfCancellationRequested()
        {
            if (IsCancellationRequested)
            {
                throw new OperationCanceledException(this);
            }
        }

        public bool Equals(CancellationToken other)
        {
            return object.ReferenceEquals(_source, other._source);
        }

        public override bool Equals(object obj)
        {
            return obj is CancellationToken && Equals((CancellationToken)obj);
        }

        public override int GetHashCode()
        {
            return _source == null ? 0 : _source.GetHashCode();
        }

        public static bool operator ==(CancellationToken left, CancellationToken right)
        {
            return left.Equals(right);
        }

        public static bool operator !=(CancellationToken left, CancellationToken right)
        {
            return !left.Equals(right);
        }
    }
}

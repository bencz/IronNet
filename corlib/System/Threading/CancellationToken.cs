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

        private static readonly Action<object> s_actionToActionObjShunt = state => ((Action)state)();

        // The callback runs under the ExecutionContext current here; with useSynchronizationContext it is sent to the
        // SynchronizationContext current here, as in .NET.
        public CancellationTokenRegistration Register(Action callback)
        {
            return Register(callback, false);
        }

        public CancellationTokenRegistration Register(Action callback, bool useSynchronizationContext)
        {
            if (callback == null)
            {
                throw new ArgumentNullException(nameof(callback));
            }

            return Register(s_actionToActionObjShunt, callback, useSynchronizationContext, true);
        }

        public CancellationTokenRegistration Register(Action<object> callback, object state)
        {
            return Register(callback, state, false);
        }

        public CancellationTokenRegistration Register(Action<object> callback, object state, bool useSynchronizationContext)
        {
            if (callback == null)
            {
                throw new ArgumentNullException(nameof(callback));
            }

            return Register(callback, state, useSynchronizationContext, true);
        }

        // Neither context is captured (.NET's UnsafeRegister), for the runtime's own registrations.
        internal CancellationTokenRegistration UnsafeRegister(Action<object> callback, object state)
        {
            return Register(callback, state, false, false);
        }

        private CancellationTokenRegistration Register(Action<object> callback, object state, bool useSynchronizationContext, bool useExecutionContext)
        {
            CancellationTokenSource source = _source;
            if (source == null)
            {
                return default(CancellationTokenRegistration);
            }

            SynchronizationContext synchronizationContext = useSynchronizationContext ? SynchronizationContext.Current : null;
            ExecutionContext executionContext = useExecutionContext ? ExecutionContext.Capture() : null;
            return source.Register(callback, state, synchronizationContext, executionContext);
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

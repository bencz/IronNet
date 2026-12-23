using System.Collections.Generic;

namespace System.Threading
{
    public struct CancellationTokenRegistration : IDisposable, IEquatable<CancellationTokenRegistration>
    {
        private readonly CancellationTokenSource _source;
        private readonly CancellationTokenSource.CallbackRegistration _registration;

        internal CancellationTokenRegistration(CancellationTokenSource source, CancellationTokenSource.CallbackRegistration registration)
        {
            _source = source;
            _registration = registration;
        }

        public void Dispose()
        {
            if (_source != null)
            {
                _source.Unregister(_registration);
            }
        }

        public bool Equals(CancellationTokenRegistration other)
        {
            return object.ReferenceEquals(_source, other._source) && object.ReferenceEquals(_registration, other._registration);
        }

        public override bool Equals(object obj)
        {
            return obj is CancellationTokenRegistration && Equals((CancellationTokenRegistration)obj);
        }

        public override int GetHashCode()
        {
            return _registration == null ? 0 : _registration.GetHashCode();
        }

        public static bool operator ==(CancellationTokenRegistration left, CancellationTokenRegistration right)
        {
            return left.Equals(right);
        }

        public static bool operator !=(CancellationTokenRegistration left, CancellationTokenRegistration right)
        {
            return !left.Equals(right);
        }
    }
}

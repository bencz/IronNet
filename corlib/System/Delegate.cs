// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Delegate.cs
// (adapted for IronNet: the runtime's delegate layout, see below; no dynamic invocation or delegate creation).

using System.Reflection;
using System.Runtime.CompilerServices;

namespace System
{
    // The runtime reads _target and _methodPtr (an iron_runtime_method_t, already resolved for virtual targets) by
    // name to construct and invoke delegates (src/runtime/exec.c); MulticastDelegate adds _invocationList.
    public abstract class Delegate : ICloneable
    {
        // Written only by the runtime's delegate construction.
        internal object _target = null;
        internal IntPtr _methodPtr;

        protected Delegate(object target, string method)
        {
            ArgumentNullException.ThrowIfNull(target);
            ArgumentNullException.ThrowIfNull(method);
            throw new PlatformNotSupportedException();
        }

        protected Delegate(Type target, string method)
        {
            ArgumentNullException.ThrowIfNull(target);
            ArgumentNullException.ThrowIfNull(method);
            throw new PlatformNotSupportedException();
        }

        public object Target => _target;

        public MethodInfo Method => GetMethodImpl();

        protected virtual MethodInfo GetMethodImpl()
        {
            return (MethodInfo)GetMethodCore();
        }

        // The reflection object of _methodPtr.
        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern MethodBase GetMethodCore();

        public virtual object Clone()
        {
            return MemberwiseClone();
        }

        public static Delegate Combine(Delegate a, Delegate b)
        {
            if (a is null)
            {
                return b;
            }

            return a.CombineImpl(b);
        }

        public static Delegate Combine(params Delegate[] delegates)
        {
            Delegate d = null;
            if (delegates != null && delegates.Length != 0)
            {
                d = delegates[0];
                for (int i = 1; i < delegates.Length; i++)
                {
                    d = Combine(d, delegates[i]);
                }
            }

            return d;
        }

        protected virtual Delegate CombineImpl(Delegate d)
        {
            throw new MulticastNotSupportedException(SR.Multicast_Combine);
        }

        public static Delegate Remove(Delegate source, Delegate value)
        {
            if (source == null)
            {
                return null;
            }

            if (value == null)
            {
                return source;
            }

            if (source.GetType() != value.GetType())
            {
                throw new ArgumentException(SR.Arg_DlgtTypeMis);
            }

            return source.RemoveImpl(value);
        }

        public static Delegate RemoveAll(Delegate source, Delegate value)
        {
            Delegate newDelegate;

            do
            {
                newDelegate = source;
                source = Remove(source, value);
            }
            while (newDelegate != source);

            return newDelegate;
        }

        protected virtual Delegate RemoveImpl(Delegate d)
        {
            return d.Equals(this) ? null : this;
        }

        public virtual Delegate[] GetInvocationList()
        {
            return new Delegate[] { this };
        }

        // A delegate without an invocation list: the same type, target and method.
        public override bool Equals(object obj)
        {
            if (obj == null || obj.GetType() != GetType())
            {
                return false;
            }

            Delegate other = (Delegate)obj;
            return ReferenceEquals(_target, other._target) && _methodPtr == other._methodPtr;
        }

        public override int GetHashCode()
        {
            return _methodPtr.GetHashCode() ^ (_target == null ? 0 : RuntimeHelpers.GetHashCode(_target) * 33);
        }

        public static bool operator ==(Delegate d1, Delegate d2)
        {
            if (d2 is null)
            {
                return d1 is null;
            }

            return ReferenceEquals(d2, d1) || d2.Equals(d1);
        }

        public static bool operator !=(Delegate d1, Delegate d2)
        {
            return !(d1 == d2);
        }
    }
}

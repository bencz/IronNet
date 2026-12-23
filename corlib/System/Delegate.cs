// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Delegate.cs
// and src/coreclr/System.Private.CoreLib/src/System/Delegate.CoreCLR.cs
// (adapted for IronNet: the runtime's delegate layout, see below; the binding rules of the CreateDelegate families, which
// CoreCLR applies natively, are checked here and the delegate is bound by iron_delegate_bind; no serialization).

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

        public object DynamicInvoke(params object[] args)
        {
            return DynamicInvokeImpl(args);
        }

        protected virtual object DynamicInvokeImpl(object[] args)
        {
            return GetInvokeMethod(GetType()).Invoke(this, args);
        }

        // The Invoke method of each delegate type, found once (the lookup collects every method of the type).
        private static readonly Collections.Generic.Dictionary<Type, MethodInfo> s_invokeMethods = new Collections.Generic.Dictionary<Type, MethodInfo>();

        private static MethodInfo GetInvokeMethod(Type delegateType)
        {
            lock (s_invokeMethods)
            {
                if (!s_invokeMethods.TryGetValue(delegateType, out MethodInfo invoke))
                {
                    invoke = delegateType.GetMethod("Invoke");
                    s_invokeMethods.Add(delegateType, invoke);
                }
                return invoke;
            }
        }

        // The restrictions each CreateDelegate family puts on the binding (CoreCLR's DelegateBindingFlags).
        [Flags]
        private enum DelegateBindingFlags
        {
            StaticMethodOnly = 0x1,
            InstanceMethodOnly = 0x2,
            OpenDelegateOnly = 0x4,
            ClosedDelegateOnly = 0x8,
            CaselessMatching = 0x20,
            RelaxedSignature = 0x40,
        }

        public static Delegate CreateDelegate(Type type, object firstArgument, MethodInfo method) => CreateDelegate(type, firstArgument, method, throwOnBindFailure: true);

        public static Delegate CreateDelegate(Type type, MethodInfo method) => CreateDelegate(type, method, throwOnBindFailure: true);

        public static Delegate CreateDelegate(Type type, object target, string method) => CreateDelegate(type, target, method, ignoreCase: false, throwOnBindFailure: true);

        public static Delegate CreateDelegate(Type type, object target, string method, bool ignoreCase) => CreateDelegate(type, target, method, ignoreCase, throwOnBindFailure: true);

        public static Delegate CreateDelegate(Type type, Type target, string method) => CreateDelegate(type, target, method, ignoreCase: false, throwOnBindFailure: true);

        public static Delegate CreateDelegate(Type type, Type target, string method, bool ignoreCase) => CreateDelegate(type, target, method, ignoreCase, throwOnBindFailure: true);

        // Closed instance delegates only, with the exact signature, to a method of the target's type or a base type.
        public static Delegate CreateDelegate(Type type, object target, string method, bool ignoreCase, bool throwOnBindFailure)
        {
            ArgumentNullException.ThrowIfNull(type);
            ArgumentNullException.ThrowIfNull(target);
            ArgumentNullException.ThrowIfNull(method);
            ValidateDelegateType(type, nameof(type));

            DelegateBindingFlags flags = DelegateBindingFlags.InstanceMethodOnly | DelegateBindingFlags.ClosedDelegateOnly | (ignoreCase ? DelegateBindingFlags.CaselessMatching : 0);
            return BindToMethodName(type, target, target.GetType(), method, flags, throwOnBindFailure);
        }

        // Open static delegates only, with the exact signature, to a method of target or a base type.
        public static Delegate CreateDelegate(Type type, Type target, string method, bool ignoreCase, bool throwOnBindFailure)
        {
            ArgumentNullException.ThrowIfNull(type);
            ArgumentNullException.ThrowIfNull(target);
            ArgumentNullException.ThrowIfNull(method);
            if (target.ContainsGenericParameters)
            {
                throw new ArgumentException(SR.Arg_UnboundGenParam, nameof(target));
            }
            ValidateDelegateType(type, nameof(type));

            DelegateBindingFlags flags = DelegateBindingFlags.StaticMethodOnly | DelegateBindingFlags.OpenDelegateOnly | (ignoreCase ? DelegateBindingFlags.CaselessMatching : 0);
            return BindToMethodName(type, null, target, method, flags, throwOnBindFailure);
        }

        // Open delegates only (static, or instance with the this from the first argument), with relaxed signatures.
        public static Delegate CreateDelegate(Type type, MethodInfo method, bool throwOnBindFailure)
        {
            ArgumentNullException.ThrowIfNull(type);
            ArgumentNullException.ThrowIfNull(method);
            ValidateMethod(method);
            ValidateDelegateType(type, nameof(type));

            return BindOrThrow(type, null, method, DelegateBindingFlags.OpenDelegateOnly | DelegateBindingFlags.RelaxedSignature, throwOnBindFailure);
        }

        // Every shape: open or closed over firstArgument (null included), static or instance, with relaxed signatures.
        public static Delegate CreateDelegate(Type type, object firstArgument, MethodInfo method, bool throwOnBindFailure)
        {
            ArgumentNullException.ThrowIfNull(type);
            ArgumentNullException.ThrowIfNull(method);
            ValidateMethod(method);
            ValidateDelegateType(type, nameof(type));

            return BindOrThrow(type, firstArgument, method, DelegateBindingFlags.RelaxedSignature, throwOnBindFailure);
        }

        internal static Delegate CreateDelegateForMethodInfo(Type delegateType, object firstArgument, MethodInfo method, bool openOnly)
        {
            ArgumentNullException.ThrowIfNull(delegateType);
            ValidateDelegateType(delegateType, nameof(delegateType));

            DelegateBindingFlags flags = DelegateBindingFlags.RelaxedSignature | (openOnly ? DelegateBindingFlags.OpenDelegateOnly : 0);
            return BindOrThrow(delegateType, firstArgument, method, flags, throwOnBindFailure: true);
        }

        private static void ValidateMethod(MethodInfo method)
        {
            if (method is not RuntimeMethodInfo)
            {
                throw new ArgumentException(SR.Argument_MustBeRuntimeMethodInfo, nameof(method));
            }
        }

        // A delegate type is a class derived directly from MulticastDelegate (RuntimeType.IsDelegate).
        private static void ValidateDelegateType(Type type, string paramName)
        {
            if (type.BaseType != typeof(MulticastDelegate))
            {
                throw new ArgumentException(SR.Arg_MustBeDelegate, paramName);
            }
        }

        private static Delegate BindOrThrow(Type type, object firstArgument, MethodInfo method, DelegateBindingFlags flags, bool throwOnBindFailure)
        {
            Delegate d = Bind(type, firstArgument, method, flags);
            if (d == null && throwOnBindFailure)
            {
                throw new ArgumentException(SR.Arg_DlgtTargMeth);
            }
            return d;
        }

        private static Delegate BindToMethodName(Type type, object target, Type methodType, string method, DelegateBindingFlags flags, bool throwOnBindFailure)
        {
            StringComparison comparison = (flags & DelegateBindingFlags.CaselessMatching) != 0 ? StringComparison.OrdinalIgnoreCase : StringComparison.Ordinal;
            BindingFlags lookup = BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly |
                                  ((flags & DelegateBindingFlags.StaticMethodOnly) != 0 ? BindingFlags.Static : BindingFlags.Instance);
            for (Type current = methodType; current != null; current = current.BaseType)
            {
                MethodInfo[] candidates = current.GetMethods(lookup);
                for (int i = 0; i < candidates.Length; i++)
                {
                    if (string.Equals(candidates[i].Name, method, comparison))
                    {
                        Delegate d = Bind(type, target, candidates[i], flags);
                        if (d != null)
                        {
                            return d;
                        }
                    }
                }
            }

            if (throwOnBindFailure)
            {
                throw new ArgumentException(SR.Arg_DlgtTargMeth);
            }
            return null;
        }

        // The delegate of type bound to method under the restrictions of flags, or null when it does not bind. The shape
        // follows from the parameter counts (II.14.6): closed when the method takes one argument more than Invoke (its
        // this, or a static method's first parameter), open when it takes as many.
        private static Delegate Bind(Type type, object target, MethodInfo method, DelegateBindingFlags flags)
        {
            if (type.ContainsGenericParameters || method.ContainsGenericParameters)
            {
                return null;
            }

            MethodInfo invoke = GetInvokeMethod(type);
            ParameterInfo[] invokeParameters = invoke.GetParameters();
            ParameterInfo[] methodParameters = method.GetParameters();
            bool isStatic = method.IsStatic;
            bool closed = methodParameters.Length + (isStatic ? 0 : 1) == invokeParameters.Length + 1;
            if (((flags & DelegateBindingFlags.StaticMethodOnly) != 0 && !isStatic) ||
                ((flags & DelegateBindingFlags.InstanceMethodOnly) != 0 && isStatic) ||
                ((flags & DelegateBindingFlags.OpenDelegateOnly) != 0 && closed) ||
                ((flags & DelegateBindingFlags.ClosedDelegateOnly) != 0 && !closed))
            {
                return null;
            }

            // Without relaxed signatures (the families that bind by name, whose shapes give Invoke and the method the
            // same parameter list) every type is identical.
            if ((flags & DelegateBindingFlags.RelaxedSignature) == 0)
            {
                if (invoke.ReturnType != method.ReturnType || !Type.SameParameterTypes(invoke, method))
                {
                    return null;
                }
            }

            return BindCore(type, target, method);
        }

        // iron_delegate_bind: the delegate, or null when the method does not bind to the delegate type.
        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern Delegate BindCore(Type delegateType, object target, MethodInfo method);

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

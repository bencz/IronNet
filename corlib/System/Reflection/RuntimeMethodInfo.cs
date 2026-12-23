using System.Runtime.CompilerServices;

namespace System.Reflection
{
    internal sealed class RuntimeMethodInfo : MethodInfo
    {
        internal RuntimeMethodInfo(IntPtr handle)
        {
            SetHandle(handle);
        }

        public override Delegate CreateDelegate(Type delegateType) => Delegate.CreateDelegateForMethodInfo(delegateType, null, this, openOnly: true);

        public override Delegate CreateDelegate(Type delegateType, object target) => Delegate.CreateDelegateForMethodInfo(delegateType, target, this, openOnly: false);

        public override extern string Name { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern Type DeclaringType { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern MethodAttributes Attributes { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern Type ReturnType { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern bool ContainsGenericParameters { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern bool IsGenericMethod { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern bool IsGenericMethodDefinition { [MethodImpl(MethodImplOptions.InternalCall)] get; }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public override extern ParameterInfo[] GetParameters();

        [MethodImpl(MethodImplOptions.InternalCall)]
        public override extern Type[] GetGenericArguments();

        [MethodImpl(MethodImplOptions.InternalCall)]
        public override extern MethodInfo GetGenericMethodDefinition();

        [MethodImpl(MethodImplOptions.InternalCall)]
        public override extern MethodInfo MakeGenericMethod(params Type[] typeArguments);

        public override object Invoke(object obj, object[] parameters)
        {
            InvokeUtils.ValidateInvokable(this);
            InvokeUtils.ValidateInvokeTarget(this, obj);
            ParameterInfo[] signature = GetParameters();
            object[] arguments = InvokeUtils.CheckArguments(signature, parameters, out bool hasByRef);
            object result;
            try
            {
                result = InvokeCore(obj, arguments);
            }
            catch (Exception e)
            {
                throw new TargetInvocationException(e);
            }
            if (hasByRef)
            {
                InvokeUtils.CopyBack(signature, arguments, parameters);
            }
            return result;
        }

        // Calls the method (resolved on obj when it is virtual) with arguments already checked by InvokeUtils.
        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern object InvokeCore(object obj, object[] arguments);
    }
}

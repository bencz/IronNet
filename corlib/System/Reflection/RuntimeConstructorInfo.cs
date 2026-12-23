using System.Runtime.CompilerServices;

namespace System.Reflection
{
    internal sealed class RuntimeConstructorInfo : ConstructorInfo
    {
        internal RuntimeConstructorInfo(IntPtr handle)
        {
            SetHandle(handle);
        }

        public override extern string Name { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern Type DeclaringType { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern MethodAttributes Attributes { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern bool ContainsGenericParameters { [MethodImpl(MethodImplOptions.InternalCall)] get; }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public override extern ParameterInfo[] GetParameters();

        // Runs the constructor on an existing object, as .NET does for MethodBase.Invoke with a target; the type
        // initializer runs as the runtime runs it, once (RuntimeHelpers.RunClassConstructor). Only a constructor of an
        // open generic type cannot be invoked this way.
        public override object Invoke(object obj, object[] parameters)
        {
            if (DeclaringType.ContainsGenericParameters)
            {
                ThrowNoInvoke();
            }
            if (IsStatic)
            {
                InvokeUtils.CheckArguments(GetParameters(), parameters, out _);
                Runtime.CompilerServices.RuntimeHelpers.RunClassConstructorCore(DeclaringType);
                return null;
            }
            InvokeUtils.ValidateInvokeTarget(this, obj);
            Run(obj, parameters);
            return null;
        }

        // Creating an object also needs a concrete type and an instance constructor.
        internal override object Construct(object[] parameters)
        {
            Type type = DeclaringType;
            if (type.ContainsGenericParameters || type.IsAbstract || IsStatic)
            {
                ThrowNoInvoke();
            }
            return Run(null, parameters);
        }

        // The exception of .NET's ThrowNoInvokeException (RuntimeConstructorInfo.CheckCanCreateInstance), in its order.
        private void ThrowNoInvoke()
        {
            Type type = DeclaringType;
            if (type.IsInterface)
            {
                throw new MemberAccessException(SR.Format(SR.Acc_CreateInterfaceEx, type));
            }
            if (type.IsAbstract)
            {
                throw new MemberAccessException(SR.Format(SR.Acc_CreateAbstEx, type));
            }
            if (type.ContainsGenericParameters)
            {
                throw new MemberAccessException(SR.Format(SR.Acc_CreateGenericEx, type));
            }
            if (IsStatic)
            {
                throw new MemberAccessException(SR.Acc_NotClassInit);
            }
            throw new TargetException();
        }

        private object Run(object obj, object[] parameters)
        {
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

        // Runs the constructor on obj, or on a new object when obj is null, and returns that object.
        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern object InvokeCore(object obj, object[] arguments);
    }
}

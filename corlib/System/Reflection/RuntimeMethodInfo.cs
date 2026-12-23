using System.Runtime.CompilerServices;

namespace System.Reflection
{
    internal sealed class RuntimeMethodInfo : MethodInfo
    {
        internal RuntimeMethodInfo(IntPtr handle)
        {
            SetHandle(handle);
        }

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

        [MethodImpl(MethodImplOptions.InternalCall)]
        public override extern object Invoke(object obj, object[] parameters);
    }
}

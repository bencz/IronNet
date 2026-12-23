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

        [MethodImpl(MethodImplOptions.InternalCall)]
        public override extern object Invoke(object obj, object[] parameters);
    }
}

using System.Runtime.CompilerServices;

namespace System.Reflection
{
    internal sealed class RuntimeFieldInfo : FieldInfo
    {
        internal RuntimeFieldInfo(IntPtr handle)
        {
            SetHandle(handle);
        }

        public override extern string Name { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern Type DeclaringType { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern Type FieldType { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern FieldAttributes Attributes { [MethodImpl(MethodImplOptions.InternalCall)] get; }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public override extern object GetValue(object obj);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public override extern void SetValue(object obj, object value);
    }
}

using System.Runtime.CompilerServices;

namespace System.Reflection
{
    internal sealed class RuntimeParameterInfo : ParameterInfo
    {
        internal RuntimeParameterInfo(IntPtr handle) : base(handle) { }

        public override extern string Name { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern Type ParameterType { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern int Position { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern bool IsOptional { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern object DefaultValue { [MethodImpl(MethodImplOptions.InternalCall)] get; }
    }
}

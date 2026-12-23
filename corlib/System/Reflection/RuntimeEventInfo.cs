using System.Runtime.CompilerServices;

namespace System.Reflection
{
    internal sealed class RuntimeEventInfo : EventInfo
    {
        internal RuntimeEventInfo(IntPtr handle)
        {
            SetHandle(handle);
        }

        public override extern string Name { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern Type DeclaringType { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern EventAttributes Attributes { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern Type EventHandlerType { [MethodImpl(MethodImplOptions.InternalCall)] get; }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public override extern MethodInfo GetAddMethod();

        [MethodImpl(MethodImplOptions.InternalCall)]
        public override extern MethodInfo GetRemoveMethod();

        [MethodImpl(MethodImplOptions.InternalCall)]
        public override extern MethodInfo GetRaiseMethod();
    }
}

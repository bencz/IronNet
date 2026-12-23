using System.Runtime.CompilerServices;

namespace System.Reflection
{
    internal sealed class RuntimeAssembly : Assembly
    {
        private IntPtr _handle;

        internal RuntimeAssembly(IntPtr handle)
        {
            _handle = handle;
        }

        public override extern string FullName
        {
            [MethodImpl(MethodImplOptions.InternalCall)]
            get;
        }

        public override extern string Location
        {
            [MethodImpl(MethodImplOptions.InternalCall)]
            get;
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public override extern Type[] GetTypes();

        [MethodImpl(MethodImplOptions.InternalCall)]
        protected override extern Type GetTypeCore(string name, bool ignoreCase);
    }
}

namespace System.Runtime.CompilerServices
{
    public static class RuntimeHelpers
    {
        // A string object is its UInt32 length followed by its UTF-16 code units (src/corlib/string.c, iron_string_get_chars).
        public static int OffsetToStringData => 4;
        
        // The identity hash of o, whatever its type overrides (0 for null).
        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern int GetHashCode(object o);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern void InitializeArray(Array array, RuntimeFieldHandle fldHandle);

        public static void RunClassConstructor(RuntimeTypeHandle type)
        {
            if (type.Value == IntPtr.Zero)
            {
                throw new ArgumentException(SR.InvalidOperation_HandleIsNotInitialized, nameof(type));
            }
            RunClassConstructorCore(Type.GetTypeFromHandle(type));
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void RunClassConstructorCore(Type type);

        public static void EnsureSufficientExecutionStack()
        {
            if (!TryEnsureSufficientExecutionStack())
            {
                throw new InsufficientExecutionStackException();
            }
        }

        // Whether the thread has the stack CoreCLR asks for to run an average .NET function: 128 KiB (64 KiB on 32-bit
        // hosts) left on the native stack and on IronIR's frame stack (src/corlib/runtime_helpers.c).
        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern bool TryEnsureSufficientExecutionStack();
    }
}

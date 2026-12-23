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
    }
}

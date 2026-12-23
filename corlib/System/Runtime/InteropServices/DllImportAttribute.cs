namespace System.Runtime.InteropServices
{
    /// <summary>
    /// Indicates that the attributed method is exposed by an unmanaged DLL as a static entry point
    /// </summary>
    [AttributeUsage(AttributeTargets.Method, Inherited = false)]
    public sealed class DllImportAttribute : Attribute
    {
        public string Value { get; }
        public string EntryPoint;
        public CharSet CharSet;
        public bool SetLastError;
        public bool ExactSpelling;
        public CallingConvention CallingConvention;
        public bool BestFitMapping;
        public bool ThrowOnUnmappableChar;
        public bool PreserveSig;

        public DllImportAttribute(string dllName)
        {
            Value = dllName;
            PreserveSig = true;
        }
    }
}

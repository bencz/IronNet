namespace System.Runtime.InteropServices
{
    /// <summary>
    /// Controls how a managed object is laid out in memory
    /// </summary>
    [AttributeUsage(AttributeTargets.Class | AttributeTargets.Struct, Inherited = false)]
    public sealed class StructLayoutAttribute : Attribute
    {
        public LayoutKind Value { get; }
        public int Pack;
        public int Size;
        public CharSet CharSet;

        public StructLayoutAttribute(LayoutKind layoutKind)
        {
            Value = layoutKind;
        }
    }
}

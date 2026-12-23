namespace System.Runtime.InteropServices
{
    /// <summary>
    /// Indicates how to marshal the data between managed and unmanaged code
    /// </summary>
    [AttributeUsage(AttributeTargets.Field | AttributeTargets.Parameter | AttributeTargets.ReturnValue, Inherited = false)]
    public sealed class MarshalAsAttribute : Attribute
    {
        public UnmanagedType Value { get; }
        public UnmanagedType ArraySubType;
        public int SizeConst;
        public short SizeParamIndex;

        public MarshalAsAttribute(UnmanagedType unmanagedType)
        {
            Value = unmanagedType;
        }

        public MarshalAsAttribute(short unmanagedType)
        {
            Value = (UnmanagedType)unmanagedType;
        }
    }
}

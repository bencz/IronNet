namespace System.Runtime.CompilerServices
{
    [AttributeUsage(AttributeTargets.Class | AttributeTargets.Struct | AttributeTargets.Property | AttributeTargets.Field | AttributeTargets.Event | AttributeTargets.Parameter | AttributeTargets.ReturnValue)]
    public sealed class NullableAttribute : Attribute
    {
        public readonly byte[] NullableFlags;
        
        public NullableAttribute(byte flag)
        {
            NullableFlags = new byte[] { flag };
        }
        
        public NullableAttribute(byte[] flags)
        {
            NullableFlags = flags;
        }
    }
}

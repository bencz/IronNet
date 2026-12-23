namespace System.Runtime.InteropServices
{
    /// <summary>
    /// Indicates the physical position of fields within the unmanaged representation
    /// </summary>
    [AttributeUsage(AttributeTargets.Field, Inherited = false)]
    public sealed class FieldOffsetAttribute : Attribute
    {
        public int Value { get; }

        public FieldOffsetAttribute(int offset)
        {
            Value = offset;
        }
    }
}

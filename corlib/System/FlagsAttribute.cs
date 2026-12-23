namespace System
{
    /// <summary>
    /// Indicates that an enumeration can be treated as a bit field
    /// </summary>
    [AttributeUsage(AttributeTargets.Enum, Inherited = false)]
    public class FlagsAttribute : Attribute
    {
        public FlagsAttribute()
        {
        }
    }
}

using System.Runtime.CompilerServices;

namespace System.Reflection
{
    /// <summary>
    /// Specifies event metadata attributes
    /// </summary>
    [Flags]
    public enum EventAttributes
    {
        None = 0x0000,
        SpecialName = 0x0200,
        RTSpecialName = 0x0400
    }
}

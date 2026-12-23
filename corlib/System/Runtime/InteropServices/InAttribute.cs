namespace System.Runtime.InteropServices
{
    /// <summary>
    /// Indicates that a method's unmanaged signature expects a locale identifier parameter
    /// </summary>
    [AttributeUsage(AttributeTargets.Parameter, Inherited = false)]
    public sealed class InAttribute : Attribute
    {
    }
}

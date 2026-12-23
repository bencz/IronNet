namespace System.Runtime.InteropServices
{
    /// <summary>
    /// Indicates that data should be marshaled from callee back to caller
    /// </summary>
    [AttributeUsage(AttributeTargets.Parameter, Inherited = false)]
    public sealed class OutAttribute : Attribute
    {
    }
}

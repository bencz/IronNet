namespace System.Runtime.CompilerServices
{
    /// <summary>
    /// Indicates that a method is an extension method
    /// </summary>
    [AttributeUsage(AttributeTargets.Method | AttributeTargets.Class | AttributeTargets.Assembly)]
    public sealed class ExtensionAttribute : Attribute
    {
        public ExtensionAttribute() { }
    }
}

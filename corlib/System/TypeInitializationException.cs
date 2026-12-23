namespace System
{
    public sealed class TypeInitializationException : SystemException
    {
        private readonly string _typeName;

        public TypeInitializationException(string fullTypeName, Exception innerException)
            : base("The type initializer for '" + (fullTypeName ?? string.Empty) + "' threw an exception.", innerException)
        {
            HResult = HResults.COR_E_TYPEINITIALIZATION;
            _typeName = fullTypeName ?? string.Empty;
        }

        public string TypeName => _typeName;
    }
}

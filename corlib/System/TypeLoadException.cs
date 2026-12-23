namespace System
{
    public class TypeLoadException : SystemException
    {
        public TypeLoadException() : base(SR.Arg_TypeLoadException)
        {
            HResult = HResults.COR_E_TYPELOAD;
        }

        public TypeLoadException(string message) : base(message ?? SR.Arg_TypeLoadException)
        {
            HResult = HResults.COR_E_TYPELOAD;
        }

        public TypeLoadException(string message, Exception inner) : base(message ?? SR.Arg_TypeLoadException, inner)
        {
            HResult = HResults.COR_E_TYPELOAD;
        }

        // The runtime raises a failed type load through this constructor (exec.c, throw_unresolved_token).
        internal TypeLoadException(string message, string typeName) : base(message)
        {
            HResult = HResults.COR_E_TYPELOAD;
            _className = typeName;
        }

        private readonly string _className;

        public string TypeName => _className ?? string.Empty;
    }
}

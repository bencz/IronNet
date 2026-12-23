namespace System
{
    public class BadImageFormatException : SystemException
    {
        private const string FormatMessage = "An attempt was made to load a program with an incorrect format.";
        private readonly string _fileName;
        private readonly bool _messageProvided;

        public BadImageFormatException() : base(SR.Arg_BadImageFormatException)
        {
            HResult = HResults.COR_E_BADIMAGEFORMAT;
            _messageProvided = true;
        }

        public BadImageFormatException(string message) : base(message)
        {
            HResult = HResults.COR_E_BADIMAGEFORMAT;
            _messageProvided = message != null;
        }

        public BadImageFormatException(string message, Exception inner) : base(message, inner)
        {
            HResult = HResults.COR_E_BADIMAGEFORMAT;
            _messageProvided = message != null;
        }

        public BadImageFormatException(string message, string fileName) : base(message)
        {
            HResult = HResults.COR_E_BADIMAGEFORMAT;
            _fileName = fileName;
            _messageProvided = message != null;
        }

        public BadImageFormatException(string message, string fileName, Exception inner) : base(message, inner)
        {
            HResult = HResults.COR_E_BADIMAGEFORMAT;
            _fileName = fileName;
            _messageProvided = message != null;
        }

        public string FileName => _fileName;

        public string FusionLog => null;

        public override string Message
        {
            get
            {
                if (_messageProvided)
                {
                    return base.Message;
                }
                return "Could not load file or assembly '" + (_fileName ?? string.Empty) + "'. " + FormatMessage + Environment.NewLine;
            }
        }

        public override string ToString()
        {
            string text = GetType().ToString() + ": " + Message;
            if (!string.IsNullOrEmpty(_fileName))
            {
                text += Environment.NewLine + "File name: '" + _fileName + "'";
            }
            if (InnerException != null)
            {
                text += " ---> " + InnerException.ToString();
            }
            if (StackTrace != null)
            {
                text += Environment.NewLine + StackTrace;
            }
            return text;
        }
    }
}

// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/IO/FileNotFoundException.cs
// (adapted for IronNet: serialization is left out; StackTrace is always null).

namespace System.IO
{
    public class FileNotFoundException : IOException
    {
        public FileNotFoundException()
            : base(SR.IO_FileNotFound)
        {
            HResult = HResults.COR_E_FILENOTFOUND;
        }

        public FileNotFoundException(string message)
            : base(message)
        {
            HResult = HResults.COR_E_FILENOTFOUND;
        }

        public FileNotFoundException(string message, Exception innerException)
            : base(message, innerException)
        {
            HResult = HResults.COR_E_FILENOTFOUND;
        }

        public FileNotFoundException(string message, string fileName)
            : base(message)
        {
            HResult = HResults.COR_E_FILENOTFOUND;
            FileName = fileName;
        }

        public FileNotFoundException(string message, string fileName, Exception innerException)
            : base(message, innerException)
        {
            HResult = HResults.COR_E_FILENOTFOUND;
            FileName = fileName;
        }

        public override string Message
        {
            get
            {
                SetMessageField();
                return _message;
            }
        }

        private void SetMessageField()
        {
            if (_message == null)
            {
                if (FileName == null && HResult == HResults.COR_E_EXCEPTION)
                {
                    _message = SR.IO_FileNotFound;
                }
                else if (FileName != null)
                {
                    _message = FileLoadException.FormatFileLoadExceptionMessage(FileName, HResult);
                }
            }
        }

        public string FileName { get; }
        public string FusionLog { get; }

        public override string ToString()
        {
            string s = GetType().ToString() + ": " + Message;

            if (!string.IsNullOrEmpty(FileName))
            {
                s += Environment.NewLine + SR.Format(SR.IO_FileName_Name, FileName);
            }

            if (InnerException != null)
            {
                s += Environment.NewLine + InnerExceptionPrefix + InnerException.ToString();
            }

            if (StackTrace != null)
            {
                s += Environment.NewLine + StackTrace;
            }

            if (FusionLog != null)
            {
                s += Environment.NewLine + Environment.NewLine + FusionLog;
            }
            return s;
        }
    }
}

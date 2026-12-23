// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/IO/FileLoadException.cs
// and src/coreclr/System.Private.CoreLib/src/System/IO/FileLoadException.CoreCLR.cs
// (adapted for IronNet: serialization is left out; StackTrace is always null; the text for an HRESULT comes from a
// table of the codes the loader and these types use, where CoreCLR asks the system's message tables).

namespace System.IO
{
    public class FileLoadException : IOException
    {
        public FileLoadException()
            : base(SR.IO_FileLoad)
        {
            HResult = HResults.COR_E_FILELOAD;
        }

        public FileLoadException(string message)
            : base(message)
        {
            HResult = HResults.COR_E_FILELOAD;
        }

        public FileLoadException(string message, Exception inner)
            : base(message, inner)
        {
            HResult = HResults.COR_E_FILELOAD;
        }

        public FileLoadException(string message, string fileName)
            : base(message)
        {
            HResult = HResults.COR_E_FILELOAD;
            FileName = fileName;
        }

        public FileLoadException(string message, string fileName, Exception inner)
            : base(message, inner)
        {
            HResult = HResults.COR_E_FILELOAD;
            FileName = fileName;
        }

        public override string Message => _message ??= FormatFileLoadExceptionMessage(FileName, HResult);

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

        // "Could not load file or assembly '<fileName>'. <reason>", the reason being CoreCLR's text for hResult: the
        // system message of a Win32 error (which ends with a new line on Unix), the runtime's message of a CLR error, or
        // "Error <code> (0x<code>)" for a code no table describes.
        internal static string FormatFileLoadExceptionMessage(string fileName, int hResult)
        {
            return "Could not load file or assembly '" + fileName + "'. " + GetMessageForHResult(hResult);
        }

        private static string GetMessageForHResult(int hResult)
        {
            switch (hResult)
            {
                case HResults.COR_E_FILENOTFOUND:
                    return "The system cannot find the file specified.\n";
                case unchecked((int)0x80070003):
                    return "The system cannot find the path specified.\n";
                case unchecked((int)0x80070005):
                    return "Access is denied.\n";
                case unchecked((int)0x8007000B):
                    return "An attempt was made to load a program with an incorrect format.\n";
                case HResults.COR_E_BADEXEFORMAT:
                    return SR.Arg_BadImageFormatException;
                case unchecked((int)0x80070020):
                    return "The process cannot access the file because it is being used by another process.\n (0x80070020)";
                case HResults.COR_E_FILELOAD:
                    return "Could not find or load a specific file. (0x80131621)";
                case unchecked((int)0x80131040):
                    return "The located assembly's manifest definition does not match the assembly reference. (0x80131040)";
                case unchecked((int)0x80131018):
                    return "The module was expected to contain an assembly manifest.";
                case HResults.COR_E_EXCEPTION:
                    return "General Exception (0x80131500)";
                case HResults.E_FAIL:
                    return "Error 2147500037 (0x80004005 (E_FAIL))";
                default:
                    return "Error " + unchecked((uint)hResult).ToString(Globalization.CultureInfo.InvariantCulture) + " (0x" + hResult.ToString("X8", Globalization.CultureInfo.InvariantCulture) + ")";
            }
        }
    }
}

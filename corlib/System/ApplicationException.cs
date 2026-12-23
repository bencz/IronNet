// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/ApplicationException.cs (adapted for IronNet).

namespace System
{
    public class ApplicationException : Exception
    {
        public ApplicationException()
            : base(SR.Arg_ApplicationException)
        {
            HResult = HResults.COR_E_APPLICATION;
        }

        public ApplicationException(string message)
            : base(message)
        {
            HResult = HResults.COR_E_APPLICATION;
        }

        public ApplicationException(string message, Exception innerException)
            : base(message, innerException)
        {
            HResult = HResults.COR_E_APPLICATION;
        }
    }
}

// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/FormatException.cs (adapted for IronNet).

namespace System
{
    public class FormatException : SystemException
    {
        public FormatException()
            : base(SR.Arg_FormatException)
        {
            HResult = HResults.COR_E_FORMAT;
        }

        public FormatException(string message)
            : base(message ?? SR.Arg_FormatException)
        {
            HResult = HResults.COR_E_FORMAT;
        }

        public FormatException(string message, Exception innerException)
            : base(message ?? SR.Arg_FormatException, innerException)
        {
            HResult = HResults.COR_E_FORMAT;
        }
    }
}

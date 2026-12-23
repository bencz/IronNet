// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/StackOverflowException.cs (adapted for IronNet).

namespace System
{
    public class StackOverflowException : SystemException
    {
        public StackOverflowException()
            : base(SR.Arg_StackOverflowException)
        {
            HResult = HResults.COR_E_STACKOVERFLOW;
        }

        public StackOverflowException(string message)
            : base(message ?? SR.Arg_StackOverflowException)
        {
            HResult = HResults.COR_E_STACKOVERFLOW;
        }

        public StackOverflowException(string message, Exception innerException)
            : base(message ?? SR.Arg_StackOverflowException, innerException)
        {
            HResult = HResults.COR_E_STACKOVERFLOW;
        }
    }
}

// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/OverflowException.cs (adapted for IronNet).

namespace System
{
    public class OverflowException : ArithmeticException
    {
        public OverflowException()
            : base(SR.Arg_OverflowException)
        {
            HResult = HResults.COR_E_OVERFLOW;
        }

        public OverflowException(string message)
            : base(message ?? SR.Arg_OverflowException)
        {
            HResult = HResults.COR_E_OVERFLOW;
        }

        public OverflowException(string message, Exception innerException)
            : base(message ?? SR.Arg_OverflowException, innerException)
        {
            HResult = HResults.COR_E_OVERFLOW;
        }
    }
}

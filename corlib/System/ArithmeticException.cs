// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/ArithmeticException.cs (adapted for IronNet).

namespace System
{
    public class ArithmeticException : SystemException
    {
        public ArithmeticException()
            : base(SR.Arg_ArithmeticException)
        {
            HResult = HResults.COR_E_ARITHMETIC;
        }

        public ArithmeticException(string message)
            : base(message ?? SR.Arg_ArithmeticException)
        {
            HResult = HResults.COR_E_ARITHMETIC;
        }

        public ArithmeticException(string message, Exception innerException)
            : base(message ?? SR.Arg_ArithmeticException, innerException)
        {
            HResult = HResults.COR_E_ARITHMETIC;
        }
    }
}

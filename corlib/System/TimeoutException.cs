// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/TimeoutException.cs (adapted for IronNet).

namespace System
{
    public class TimeoutException : SystemException
    {
        public TimeoutException()
            : base(SR.Arg_TimeoutException)
        {
            HResult = HResults.COR_E_TIMEOUT;
        }

        public TimeoutException(string message)
            : base(message ?? SR.Arg_TimeoutException)
        {
            HResult = HResults.COR_E_TIMEOUT;
        }

        public TimeoutException(string message, Exception innerException)
            : base(message ?? SR.Arg_TimeoutException, innerException)
        {
            HResult = HResults.COR_E_TIMEOUT;
        }
    }
}

// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Threading/ThreadStateException.cs (adapted for IronNet).

namespace System.Threading
{
    public class ThreadStateException : SystemException
    {
        public ThreadStateException()
            : base(SR.Arg_ThreadStateException)
        {
            HResult = HResults.COR_E_THREADSTATE;
        }

        public ThreadStateException(string message)
            : base(message ?? SR.Arg_ThreadStateException)
        {
            HResult = HResults.COR_E_THREADSTATE;
        }

        public ThreadStateException(string message, Exception innerException)
            : base(message ?? SR.Arg_ThreadStateException, innerException)
        {
            HResult = HResults.COR_E_THREADSTATE;
        }
    }
}

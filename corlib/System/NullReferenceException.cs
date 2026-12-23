// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/NullReferenceException.cs (adapted for IronNet).

namespace System
{
    public class NullReferenceException : SystemException
    {
        public NullReferenceException()
            : base(SR.Arg_NullReferenceException)
        {
            HResult = HResults.E_POINTER;
        }

        public NullReferenceException(string message)
            : base(message ?? SR.Arg_NullReferenceException)
        {
            HResult = HResults.E_POINTER;
        }

        public NullReferenceException(string message, Exception innerException)
            : base(message ?? SR.Arg_NullReferenceException, innerException)
        {
            HResult = HResults.E_POINTER;
        }
    }
}

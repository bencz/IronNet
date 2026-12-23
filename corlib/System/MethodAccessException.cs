// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/MethodAccessException.cs (adapted for IronNet).

namespace System
{
    public class MethodAccessException : MemberAccessException
    {
        public MethodAccessException()
            : base(SR.Arg_MethodAccessException)
        {
            HResult = HResults.COR_E_METHODACCESS;
        }

        public MethodAccessException(string message)
            : base(message ?? SR.Arg_MethodAccessException)
        {
            HResult = HResults.COR_E_METHODACCESS;
        }

        public MethodAccessException(string message, Exception innerException)
            : base(message ?? SR.Arg_MethodAccessException, innerException)
        {
            HResult = HResults.COR_E_METHODACCESS;
        }
    }
}

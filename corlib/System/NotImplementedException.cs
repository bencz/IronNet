// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/NotImplementedException.cs (adapted for IronNet).

namespace System
{
    public class NotImplementedException : SystemException
    {
        public NotImplementedException()
            : base(SR.Arg_NotImplementedException)
        {
            HResult = HResults.E_NOTIMPL;
        }

        public NotImplementedException(string message)
            : base(message ?? SR.Arg_NotImplementedException)
        {
            HResult = HResults.E_NOTIMPL;
        }

        public NotImplementedException(string message, Exception innerException)
            : base(message ?? SR.Arg_NotImplementedException, innerException)
        {
            HResult = HResults.E_NOTIMPL;
        }
    }
}

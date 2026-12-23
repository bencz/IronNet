// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/NotSupportedException.cs (adapted for IronNet).

namespace System
{
    public class NotSupportedException : SystemException
    {
        public NotSupportedException()
            : base(SR.Arg_NotSupportedException)
        {
            HResult = HResults.COR_E_NOTSUPPORTED;
        }

        public NotSupportedException(string message)
            : base(message ?? SR.Arg_NotSupportedException)
        {
            HResult = HResults.COR_E_NOTSUPPORTED;
        }

        public NotSupportedException(string message, Exception innerException)
            : base(message ?? SR.Arg_NotSupportedException, innerException)
        {
            HResult = HResults.COR_E_NOTSUPPORTED;
        }
    }
}

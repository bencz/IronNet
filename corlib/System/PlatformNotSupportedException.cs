// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/PlatformNotSupportedException.cs (adapted for IronNet).

namespace System
{
    public class PlatformNotSupportedException : NotSupportedException
    {
        public PlatformNotSupportedException()
            : base(SR.Arg_PlatformNotSupported)
        {
            HResult = HResults.COR_E_PLATFORMNOTSUPPORTED;
        }

        public PlatformNotSupportedException(string message)
            : base(message ?? SR.Arg_PlatformNotSupported)
        {
            HResult = HResults.COR_E_PLATFORMNOTSUPPORTED;
        }

        public PlatformNotSupportedException(string message, Exception innerException)
            : base(message ?? SR.Arg_PlatformNotSupported, innerException)
        {
            HResult = HResults.COR_E_PLATFORMNOTSUPPORTED;
        }
    }
}

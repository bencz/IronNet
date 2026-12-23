// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0,
// src/libraries/System.Private.CoreLib/src/System/MulticastNotSupportedException.cs (adapted for IronNet).

namespace System
{
    public sealed class MulticastNotSupportedException : SystemException
    {
        public MulticastNotSupportedException()
            : base(SR.Arg_MulticastNotSupportedException)
        {
            HResult = HResults.COR_E_MULTICASTNOTSUPPORTED;
        }

        public MulticastNotSupportedException(string message)
            : base(message ?? SR.Arg_MulticastNotSupportedException)
        {
            HResult = HResults.COR_E_MULTICASTNOTSUPPORTED;
        }

        public MulticastNotSupportedException(string message, Exception inner)
            : base(message ?? SR.Arg_MulticastNotSupportedException, inner)
        {
            HResult = HResults.COR_E_MULTICASTNOTSUPPORTED;
        }
    }
}

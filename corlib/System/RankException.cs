// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/RankException.cs (adapted for IronNet).

namespace System
{
    public class RankException : SystemException
    {
        public RankException()
            : base(SR.Arg_RankException)
        {
            HResult = HResults.COR_E_RANK;
        }

        public RankException(string message)
            : base(message ?? SR.Arg_RankException)
        {
            HResult = HResults.COR_E_RANK;
        }

        public RankException(string message, Exception innerException)
            : base(message ?? SR.Arg_RankException, innerException)
        {
            HResult = HResults.COR_E_RANK;
        }
    }
}

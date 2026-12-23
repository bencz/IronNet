// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/IndexOutOfRangeException.cs (adapted for IronNet).

namespace System
{
    public class IndexOutOfRangeException : SystemException
    {
        public IndexOutOfRangeException()
            : base(SR.Arg_IndexOutOfRangeException)
        {
            HResult = HResults.COR_E_INDEXOUTOFRANGE;
        }

        public IndexOutOfRangeException(string message)
            : base(message ?? SR.Arg_IndexOutOfRangeException)
        {
            HResult = HResults.COR_E_INDEXOUTOFRANGE;
        }

        public IndexOutOfRangeException(string message, Exception innerException)
            : base(message ?? SR.Arg_IndexOutOfRangeException, innerException)
        {
            HResult = HResults.COR_E_INDEXOUTOFRANGE;
        }
    }
}

// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/OutOfMemoryException.cs (adapted for IronNet).

namespace System
{
    public class OutOfMemoryException : SystemException
    {
        public OutOfMemoryException()
            : base(SR.Arg_OutOfMemoryException)
        {
            HResult = HResults.COR_E_OUTOFMEMORY;
        }

        public OutOfMemoryException(string message)
            : base(message ?? SR.Arg_OutOfMemoryException)
        {
            HResult = HResults.COR_E_OUTOFMEMORY;
        }

        public OutOfMemoryException(string message, Exception innerException)
            : base(message ?? SR.Arg_OutOfMemoryException, innerException)
        {
            HResult = HResults.COR_E_OUTOFMEMORY;
        }
    }
}

// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/FieldAccessException.cs (adapted for IronNet).

namespace System
{
    public class FieldAccessException : MemberAccessException
    {
        public FieldAccessException()
            : base(SR.Arg_FieldAccessException)
        {
            HResult = HResults.COR_E_FIELDACCESS;
        }

        public FieldAccessException(string message)
            : base(message ?? SR.Arg_FieldAccessException)
        {
            HResult = HResults.COR_E_FIELDACCESS;
        }

        public FieldAccessException(string message, Exception innerException)
            : base(message ?? SR.Arg_FieldAccessException, innerException)
        {
            HResult = HResults.COR_E_FIELDACCESS;
        }
    }
}

// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Reflection/TargetParameterCountException.cs
// (adapted for IronNet: serialization is left out).

namespace System.Reflection
{
    public sealed class TargetParameterCountException : ApplicationException
    {
        public TargetParameterCountException()
            : base(SR.Arg_TargetParameterCountException)
        {
            HResult = HResults.COR_E_TARGETPARAMCOUNT;
        }

        public TargetParameterCountException(string message)
            : base(message ?? SR.Arg_TargetParameterCountException)
        {
            HResult = HResults.COR_E_TARGETPARAMCOUNT;
        }

        public TargetParameterCountException(string message, Exception inner)
            : base(message ?? SR.Arg_TargetParameterCountException, inner)
        {
            HResult = HResults.COR_E_TARGETPARAMCOUNT;
        }
    }
}

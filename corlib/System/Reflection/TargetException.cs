// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Reflection/TargetException.cs
// (adapted for IronNet: serialization is left out).

namespace System.Reflection
{
    public class TargetException : ApplicationException
    {
        public TargetException()
            : this(null)
        {
        }

        public TargetException(string message)
            : this(message, null)
        {
        }

        public TargetException(string message, Exception inner)
            : base(message, inner)
        {
            HResult = HResults.COR_E_TARGET;
        }
    }
}

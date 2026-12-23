// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Threading/SemaphoreFullException.cs (adapted for IronNet: no serialization constructor).

namespace System.Threading
{
    public class SemaphoreFullException : SystemException
    {
        public SemaphoreFullException() : base(SR.Threading_SemaphoreFullException)
        {
        }

        public SemaphoreFullException(string message) : base(message ?? SR.Threading_SemaphoreFullException)
        {
        }

        public SemaphoreFullException(string message, Exception innerException) : base(message ?? SR.Threading_SemaphoreFullException, innerException)
        {
        }
    }
}

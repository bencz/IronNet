// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/ArgumentNullException.cs (adapted for IronNet).

using System.Runtime.CompilerServices;

namespace System
{
    public class ArgumentNullException : ArgumentException
    {
        public ArgumentNullException()
            : base(SR.ArgumentNull_Generic)
        {
            HResult = HResults.E_POINTER;
        }

        public ArgumentNullException(string paramName)
            : base(SR.ArgumentNull_Generic, paramName)
        {
            HResult = HResults.E_POINTER;
        }

        public ArgumentNullException(string message, Exception innerException)
            : base(message ?? SR.ArgumentNull_Generic, innerException)
        {
            HResult = HResults.E_POINTER;
        }

        public ArgumentNullException(string paramName, string message)
            : base(message ?? SR.ArgumentNull_Generic, paramName)
        {
            HResult = HResults.E_POINTER;
        }

        public static void ThrowIfNull(object argument, [CallerArgumentExpression(nameof(argument))] string paramName = null)
        {
            if (argument is null)
            {
                throw new ArgumentNullException(paramName);
            }
        }

        public static unsafe void ThrowIfNull(void* argument, [CallerArgumentExpression(nameof(argument))] string paramName = null)
        {
            if (argument == null)
            {
                throw new ArgumentNullException(paramName);
            }
        }
    }
}

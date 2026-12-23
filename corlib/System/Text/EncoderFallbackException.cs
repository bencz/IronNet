// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Text/EncoderExceptionFallback.cs
// (the exception only; adapted for IronNet).

namespace System.Text
{
    public sealed class EncoderFallbackException : ArgumentException
    {
        private readonly char _charUnknown;
        private readonly int _index;

        public EncoderFallbackException()
            : base(SR.Arg_ArgumentException)
        {
            HResult = HResults.COR_E_ARGUMENT;
        }

        public EncoderFallbackException(string message)
            : base(message)
        {
            HResult = HResults.COR_E_ARGUMENT;
        }

        public EncoderFallbackException(string message, Exception innerException)
            : base(message, innerException)
        {
            HResult = HResults.COR_E_ARGUMENT;
        }

        internal EncoderFallbackException(string message, char charUnknown, int index)
            : base(message)
        {
            _charUnknown = charUnknown;
            _index = index;
        }

        public char CharUnknown => _charUnknown;

        // Set only for an unencodable surrogate pair; the corlib's encodings encode every well-formed pair.
        public char CharUnknownHigh => '\0';

        public char CharUnknownLow => '\0';

        public int Index => _index;

        public bool IsUnknownSurrogate()
        {
            return CharUnknownHigh != '\0';
        }
    }
}

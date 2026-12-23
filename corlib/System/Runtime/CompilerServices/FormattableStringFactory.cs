// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Runtime/CompilerServices/FormattableStringFactory.cs

namespace System.Runtime.CompilerServices
{
    // C# turns an interpolated string converted to FormattableString or IFormattable into a call of Create.
    public static class FormattableStringFactory
    {
        public static FormattableString Create(string format, params object[] arguments)
        {
            ArgumentNullException.ThrowIfNull(format);
            ArgumentNullException.ThrowIfNull(arguments);

            return new ConcreteFormattableString(format, arguments);
        }

        private sealed class ConcreteFormattableString : FormattableString
        {
            private readonly string _format;
            private readonly object[] _arguments;

            internal ConcreteFormattableString(string format, object[] arguments)
            {
                _format = format;
                _arguments = arguments;
            }

            public override string Format => _format;

            public override object[] GetArguments()
            {
                return _arguments;
            }

            public override int ArgumentCount => _arguments.Length;

            public override object GetArgument(int index)
            {
                return _arguments[index];
            }

            public override string ToString(IFormatProvider formatProvider)
            {
                return string.Format(formatProvider, _format, _arguments);
            }
        }
    }
}

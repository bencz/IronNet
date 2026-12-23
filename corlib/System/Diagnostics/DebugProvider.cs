// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Diagnostics/DebugProvider.cs
// and DebugProvider.Unix.cs (adapted for IronNet: internal, as .NET Standard 2.0 has no DebugProvider; there are no
// stack traces and no debugger).

using System.Runtime.CompilerServices;

namespace System.Diagnostics
{
    internal sealed class DebugProvider
    {
        private static readonly object s_lock = new object();

        private bool _needIndent = true;

        private string _indentString;

        public void Fail(string message, string detailMessage)
        {
            // .NET adds the stack trace of the caller, which the VM does not record yet.
            string stackTrace = string.Empty;
            WriteAssert(stackTrace, message, detailMessage);
            FailCore(stackTrace, message, detailMessage, "Assertion failed.");
        }

        internal void WriteAssert(string stackTrace, string message, string detailMessage)
        {
            WriteLine(SR.DebugAssertBanner + Environment.NewLine
                   + SR.DebugAssertShortMessage + Environment.NewLine
                   + message + Environment.NewLine
                   + SR.DebugAssertLongMessage + Environment.NewLine
                   + detailMessage + Environment.NewLine
                   + stackTrace);
        }

        public void Write(string message)
        {
            lock (s_lock)
            {
                if (message == null)
                {
                    WriteCore(string.Empty);
                    return;
                }
                if (_needIndent)
                {
                    message = GetIndentString() + message;
                    _needIndent = false;
                }
                WriteCore(message);
                if (message.EndsWith(Environment.NewLine, StringComparison.Ordinal))
                {
                    _needIndent = true;
                }
            }
        }

        public void WriteLine(string message)
        {
            Write(message + Environment.NewLine);
        }

        // No debugger can attach, so a failed assertion ends the process, as .NET does when none is attached.
        private static void FailCore(string stackTrace, string message, string detailMessage, string errorSource)
        {
            string text = errorSource + Environment.NewLine + Terminate(message) + Terminate(detailMessage) + stackTrace;
            if (text.EndsWith(Environment.NewLine, StringComparison.Ordinal))
            {
                text = text.Substring(0, text.Length - Environment.NewLine.Length);
            }
            Environment.FailFast(text);
        }

        // No debugger can attach, so the text goes to the platform's debug log, as .NET sends it there without a
        // listening debugger (src/corlib/environment.c). Standard output and standard error receive nothing.
        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void WriteCore(string message);

        private static string Terminate(string s)
        {
            if (s == null)
            {
                return s;
            }

            s = s.Trim();
            if (s.Length > 0)
            {
                s += Environment.NewLine;
            }

            return s;
        }

        private string GetIndentString()
        {
            int indentCount = Debug.IndentSize * Debug.IndentLevel;
            if (_indentString?.Length == indentCount)
            {
                return _indentString;
            }
            return _indentString = new string(' ', indentCount);
        }
    }
}

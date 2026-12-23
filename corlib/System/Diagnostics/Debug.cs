// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Diagnostics/Debug.cs
// (adapted for IronNet: the members of the .NET Standard 2.0 contract; the interpolated string handlers and
// SetProvider of newer .NET are left out, and the per-thread indent level lives in Thread).

#define DEBUG

using System.Threading;

namespace System.Diagnostics
{
    // Every member is conditional on DEBUG, so calls compiled without it are removed.
    public static class Debug
    {
        private static readonly DebugProvider s_provider = new DebugProvider();

        private static volatile int s_indentSize = 4;

        public static bool AutoFlush
        {
            get => true;
            set { }
        }

        public static int IndentLevel
        {
            get => Thread.CurrentThread._debugIndentLevel;
            set => Thread.CurrentThread._debugIndentLevel = value < 0 ? 0 : value;
        }

        public static int IndentSize
        {
            get => s_indentSize;
            set => s_indentSize = value < 0 ? 0 : value;
        }

        [Conditional("DEBUG")]
        public static void Close() { }

        [Conditional("DEBUG")]
        public static void Flush() { }

        [Conditional("DEBUG")]
        public static void Indent() =>
            IndentLevel++;

        [Conditional("DEBUG")]
        public static void Unindent() =>
            IndentLevel--;

        [Conditional("DEBUG")]
        public static void Print(string message) =>
            WriteLine(message);

        [Conditional("DEBUG")]
        public static void Print(string format, params object[] args) =>
            WriteLine(string.Format(null, format, args));

        [Conditional("DEBUG")]
        public static void Assert(bool condition) =>
            Assert(condition, string.Empty, string.Empty);

        [Conditional("DEBUG")]
        public static void Assert(bool condition, string message) =>
            Assert(condition, message, string.Empty);

        [Conditional("DEBUG")]
        public static void Assert(bool condition, string message, string detailMessage)
        {
            if (!condition)
            {
                Fail(message, detailMessage);
            }
        }

        [Conditional("DEBUG")]
        public static void Assert(bool condition, string message, string detailMessageFormat, params object[] args) =>
            Assert(condition, message, string.Format(detailMessageFormat, args));

        [Conditional("DEBUG")]
        public static void Fail(string message) =>
            Fail(message, string.Empty);

        [Conditional("DEBUG")]
        public static void Fail(string message, string detailMessage) =>
            s_provider.Fail(message, detailMessage);

        [Conditional("DEBUG")]
        public static void WriteLine(string message) =>
            s_provider.WriteLine(message);

        [Conditional("DEBUG")]
        public static void Write(string message) =>
            s_provider.Write(message);

        [Conditional("DEBUG")]
        public static void WriteLine(object value) =>
            WriteLine(value?.ToString());

        [Conditional("DEBUG")]
        public static void WriteLine(object value, string category) =>
            WriteLine(value?.ToString(), category);

        [Conditional("DEBUG")]
        public static void WriteLine(string format, params object[] args) =>
            WriteLine(string.Format(null, format, args));

        [Conditional("DEBUG")]
        public static void WriteLine(string message, string category)
        {
            if (category == null)
            {
                WriteLine(message);
            }
            else
            {
                WriteLine(category + ": " + message);
            }
        }

        [Conditional("DEBUG")]
        public static void Write(object value) =>
            Write(value?.ToString());

        [Conditional("DEBUG")]
        public static void Write(string message, string category)
        {
            if (category == null)
            {
                Write(message);
            }
            else
            {
                Write(category + ": " + message);
            }
        }

        [Conditional("DEBUG")]
        public static void Write(object value, string category) =>
            Write(value?.ToString(), category);

        [Conditional("DEBUG")]
        public static void WriteIf(bool condition, string message)
        {
            if (condition)
            {
                Write(message);
            }
        }

        [Conditional("DEBUG")]
        public static void WriteIf(bool condition, object value)
        {
            if (condition)
            {
                Write(value);
            }
        }

        [Conditional("DEBUG")]
        public static void WriteIf(bool condition, string message, string category)
        {
            if (condition)
            {
                Write(message, category);
            }
        }

        [Conditional("DEBUG")]
        public static void WriteIf(bool condition, object value, string category)
        {
            if (condition)
            {
                Write(value, category);
            }
        }

        [Conditional("DEBUG")]
        public static void WriteLineIf(bool condition, object value)
        {
            if (condition)
            {
                WriteLine(value);
            }
        }

        [Conditional("DEBUG")]
        public static void WriteLineIf(bool condition, object value, string category)
        {
            if (condition)
            {
                WriteLine(value, category);
            }
        }

        [Conditional("DEBUG")]
        public static void WriteLineIf(bool condition, string message)
        {
            if (condition)
            {
                WriteLine(message);
            }
        }

        [Conditional("DEBUG")]
        public static void WriteLineIf(bool condition, string message, string category)
        {
            if (condition)
            {
                WriteLine(message, category);
            }
        }
    }
}

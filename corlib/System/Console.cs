// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Console/src/System/Console.cs
// (adapted for IronNet: the standard streams only; no terminal control, colors or key input).

using System.IO;
using System.Text;

namespace System
{
    public static class Console
    {
        private static readonly object s_syncObject = new object();
        private static TextWriter s_out;
        private static TextWriter s_error;
        private static TextReader s_in;
        private static Encoding s_inputEncoding;
        private static Encoding s_outputEncoding;

        public static TextWriter Out
        {
            get
            {
                TextWriter writer = s_out;
                if (writer == null)
                {
                    lock (s_syncObject)
                    {
                        writer = s_out ?? (s_out = TextWriter.Synchronized(new ConsoleWriter(ConsolePal.StdOut)));
                    }
                }
                return writer;
            }
        }

        public static TextWriter Error
        {
            get
            {
                TextWriter writer = s_error;
                if (writer == null)
                {
                    lock (s_syncObject)
                    {
                        writer = s_error ?? (s_error = TextWriter.Synchronized(new ConsoleWriter(ConsolePal.StdErr)));
                    }
                }
                return writer;
            }
        }

        public static TextReader In
        {
            get
            {
                TextReader reader = s_in;
                if (reader == null)
                {
                    lock (s_syncObject)
                    {
                        reader = s_in ?? (s_in = TextReader.Synchronized(new StdInReader()));
                    }
                }
                return reader;
            }
        }

        // The console encodings are UTF-8 without a byte order mark, as .NET uses on Unix.
        public static Encoding InputEncoding
        {
            get => s_inputEncoding ?? (s_inputEncoding = new UTF8Encoding(false));
            set
            {
                ArgumentNullException.ThrowIfNull(value);
                lock (s_syncObject)
                {
                    s_inputEncoding = (Encoding)value.Clone();
                }
            }
        }

        public static Encoding OutputEncoding
        {
            get => s_outputEncoding ?? (s_outputEncoding = new UTF8Encoding(false));
            set
            {
                ArgumentNullException.ThrowIfNull(value);
                lock (s_syncObject)
                {
                    s_outputEncoding = (Encoding)value.Clone();
                }
            }
        }

        public static void SetOut(TextWriter newOut)
        {
            ArgumentNullException.ThrowIfNull(newOut);
            newOut = TextWriter.Synchronized(newOut);
            lock (s_syncObject)
            {
                s_out = newOut;
            }
        }

        public static void SetError(TextWriter newError)
        {
            ArgumentNullException.ThrowIfNull(newError);
            newError = TextWriter.Synchronized(newError);
            lock (s_syncObject)
            {
                s_error = newError;
            }
        }

        public static void SetIn(TextReader newIn)
        {
            ArgumentNullException.ThrowIfNull(newIn);
            newIn = TextReader.Synchronized(newIn);
            lock (s_syncObject)
            {
                s_in = newIn;
            }
        }

        public static Stream OpenStandardInput()
        {
            return new ConsoleStream(ConsolePal.StdIn);
        }

        public static Stream OpenStandardInput(int bufferSize)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(bufferSize);
            return new ConsoleStream(ConsolePal.StdIn);
        }

        public static Stream OpenStandardOutput()
        {
            return new ConsoleStream(ConsolePal.StdOut);
        }

        public static Stream OpenStandardOutput(int bufferSize)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(bufferSize);
            return new ConsoleStream(ConsolePal.StdOut);
        }

        public static Stream OpenStandardError()
        {
            return new ConsoleStream(ConsolePal.StdErr);
        }

        public static Stream OpenStandardError(int bufferSize)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(bufferSize);
            return new ConsoleStream(ConsolePal.StdErr);
        }

        public static int Read()
        {
            return In.Read();
        }

        public static string ReadLine()
        {
            return In.ReadLine();
        }

        public static void Write(bool value)
        {
            Out.Write(value);
        }

        public static void Write(char value)
        {
            Out.Write(value);
        }

        public static void Write(char[] value)
        {
            Out.Write(value);
        }

        public static void Write(decimal value)
        {
            Out.Write(value);
        }

        public static void Write(double value)
        {
            Out.Write(value);
        }

        public static void Write(float value)
        {
            Out.Write(value);
        }

        public static void Write(int value)
        {
            Out.Write(value);
        }

        public static void Write(uint value)
        {
            Out.Write(value);
        }

        public static void Write(long value)
        {
            Out.Write(value);
        }

        public static void Write(ulong value)
        {
            Out.Write(value);
        }

        public static void Write(object value)
        {
            Out.Write(value);
        }

        public static void Write(string value)
        {
            Out.Write(value);
        }

        public static void Write(char[] buffer, int index, int count)
        {
            Out.Write(buffer, index, count);
        }

        public static void Write(string format, object arg0)
        {
            Out.Write(format, arg0);
        }

        public static void Write(string format, object arg0, object arg1)
        {
            Out.Write(format, arg0, arg1);
        }

        public static void Write(string format, object arg0, object arg1, object arg2)
        {
            Out.Write(format, arg0, arg1, arg2);
        }

        public static void Write(string format, params object[] arg)
        {
            if (arg == null)
            {
                Out.Write(format, null, null);
            }
            else
            {
                Out.Write(format, arg);
            }
        }

        public static void WriteLine()
        {
            Out.WriteLine();
        }

        public static void WriteLine(bool value)
        {
            Out.WriteLine(value);
        }

        public static void WriteLine(char value)
        {
            Out.WriteLine(value);
        }

        public static void WriteLine(char[] value)
        {
            Out.WriteLine(value);
        }

        public static void WriteLine(decimal value)
        {
            Out.WriteLine(value);
        }

        public static void WriteLine(double value)
        {
            Out.WriteLine(value);
        }

        public static void WriteLine(float value)
        {
            Out.WriteLine(value);
        }

        public static void WriteLine(int value)
        {
            Out.WriteLine(value);
        }

        public static void WriteLine(uint value)
        {
            Out.WriteLine(value);
        }

        public static void WriteLine(long value)
        {
            Out.WriteLine(value);
        }

        public static void WriteLine(ulong value)
        {
            Out.WriteLine(value);
        }

        public static void WriteLine(object value)
        {
            Out.WriteLine(value);
        }

        public static void WriteLine(string value)
        {
            Out.WriteLine(value);
        }

        public static void WriteLine(char[] buffer, int index, int count)
        {
            Out.WriteLine(buffer, index, count);
        }

        public static void WriteLine(string format, object arg0)
        {
            Out.WriteLine(format, arg0);
        }

        public static void WriteLine(string format, object arg0, object arg1)
        {
            Out.WriteLine(format, arg0, arg1);
        }

        public static void WriteLine(string format, object arg0, object arg1, object arg2)
        {
            Out.WriteLine(format, arg0, arg1, arg2);
        }

        public static void WriteLine(string format, params object[] arg)
        {
            if (arg == null)
            {
                Out.WriteLine(format, null, null);
            }
            else
            {
                Out.WriteLine(format, arg);
            }
        }
    }
}

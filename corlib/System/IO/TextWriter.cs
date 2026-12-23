// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/IO/TextWriter.cs
// (adapted for IronNet: no span or asynchronous members).

using System.Globalization;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace System.IO
{
    // A writer of characters; a subclass implements at least Write(char) and Encoding.
    public abstract class TextWriter : MarshalByRefObject, IDisposable
    {
        public static readonly TextWriter Null = new NullTextWriter();

        private static readonly char[] s_coreNewLine = Environment.NewLine.ToCharArray();

        // The newline characters, kept with the NewLine property.
        protected char[] CoreNewLine = s_coreNewLine;
        private string _coreNewLineStr = Environment.NewLine;

        private readonly IFormatProvider _internalFormatProvider;

        protected TextWriter()
        {
        }

        protected TextWriter(IFormatProvider formatProvider)
        {
            _internalFormatProvider = formatProvider;
        }

        public virtual IFormatProvider FormatProvider => _internalFormatProvider ?? CultureInfo.CurrentCulture;

        public virtual void Close()
        {
            Dispose(true);
            GC.SuppressFinalize(this);
        }

        protected virtual void Dispose(bool disposing)
        {
        }

        public void Dispose()
        {
            Dispose(true);
            GC.SuppressFinalize(this);
        }

        public virtual void Flush()
        {
        }

        public abstract Encoding Encoding { get; }

        public virtual string NewLine
        {
            get => _coreNewLineStr;
            set
            {
                value = value ?? Environment.NewLine;
                _coreNewLineStr = value;
                CoreNewLine = value.ToCharArray();
            }
        }

        public virtual void Write(char value)
        {
        }

        public virtual void Write(char[] buffer)
        {
            if (buffer != null)
            {
                Write(buffer, 0, buffer.Length);
            }
        }

        public virtual void Write(char[] buffer, int index, int count)
        {
            ArgumentNullException.ThrowIfNull(buffer);
            ArgumentOutOfRangeException.ThrowIfNegative(index);
            ArgumentOutOfRangeException.ThrowIfNegative(count);
            if (buffer.Length - index < count)
            {
                throw new ArgumentException(SR.Argument_InvalidOffLen);
            }

            for (int i = 0; i < count; i++)
            {
                Write(buffer[index + i]);
            }
        }

        public virtual void Write(bool value)
        {
            Write(value ? "True" : "False");
        }

        public virtual void Write(int value)
        {
            Write(value.ToString(FormatProvider));
        }

        public virtual void Write(uint value)
        {
            Write(value.ToString(FormatProvider));
        }

        public virtual void Write(long value)
        {
            Write(value.ToString(FormatProvider));
        }

        public virtual void Write(ulong value)
        {
            Write(value.ToString(FormatProvider));
        }

        public virtual void Write(float value)
        {
            Write(value.ToString(FormatProvider));
        }

        public virtual void Write(decimal value)
        {
            Write(value.ToString(FormatProvider));
        }

        public virtual void Write(double value)
        {
            Write(value.ToString(FormatProvider));
        }

        public virtual void Write(string value)
        {
            if (value != null)
            {
                Write(value.ToCharArray());
            }
        }

        public virtual void Write(object value)
        {
            if (value != null)
            {
                if (value is IFormattable f)
                {
                    Write(f.ToString(null, FormatProvider));
                }
                else
                {
                    Write(value.ToString());
                }
            }
        }

        public virtual void Write(StringBuilder value)
        {
            if (value != null)
            {
                Write(value.ToString());
            }
        }

        public virtual void Write(string format, object arg0)
        {
            Write(string.Format(FormatProvider, format, arg0));
        }

        public virtual void Write(string format, object arg0, object arg1)
        {
            Write(string.Format(FormatProvider, format, arg0, arg1));
        }

        public virtual void Write(string format, object arg0, object arg1, object arg2)
        {
            Write(string.Format(FormatProvider, format, arg0, arg1, arg2));
        }

        public virtual void Write(string format, params object[] arg)
        {
            Write(string.Format(FormatProvider, format, arg));
        }

        public virtual void WriteLine()
        {
            Write(CoreNewLine);
        }

        public virtual void WriteLine(char value)
        {
            Write(value);
            WriteLine();
        }

        public virtual void WriteLine(char[] value)
        {
            Write(value);
            WriteLine();
        }

        public virtual void WriteLine(bool value)
        {
            Write(value);
            WriteLine();
        }

        public virtual void WriteLine(int value)
        {
            Write(value);
            WriteLine();
        }

        public virtual void WriteLine(uint value)
        {
            Write(value);
            WriteLine();
        }

        public virtual void WriteLine(long value)
        {
            Write(value);
            WriteLine();
        }

        public virtual void WriteLine(ulong value)
        {
            Write(value);
            WriteLine();
        }

        public virtual void WriteLine(float value)
        {
            Write(value);
            WriteLine();
        }

        public virtual void WriteLine(decimal value)
        {
            Write(value);
            WriteLine();
        }

        public virtual void WriteLine(double value)
        {
            Write(value);
            WriteLine();
        }

        public virtual void WriteLine(char[] buffer, int index, int count)
        {
            Write(buffer, index, count);
            WriteLine();
        }

        public virtual void WriteLine(string value)
        {
            if (value != null)
            {
                Write(value);
            }
            Write(_coreNewLineStr);
        }

        public virtual void WriteLine(StringBuilder value)
        {
            Write(value);
            WriteLine();
        }

        public virtual void WriteLine(object value)
        {
            if (value == null)
            {
                WriteLine();
            }
            else if (value is IFormattable f)
            {
                WriteLine(f.ToString(null, FormatProvider));
            }
            else
            {
                WriteLine(value.ToString());
            }
        }

        public virtual void WriteLine(string format, object arg0)
        {
            WriteLine(string.Format(FormatProvider, format, arg0));
        }

        public virtual void WriteLine(string format, object arg0, object arg1)
        {
            WriteLine(string.Format(FormatProvider, format, arg0, arg1));
        }

        public virtual void WriteLine(string format, object arg0, object arg1, object arg2)
        {
            WriteLine(string.Format(FormatProvider, format, arg0, arg1, arg2));
        }

        public virtual void WriteLine(string format, params object[] arg)
        {
            WriteLine(string.Format(FormatProvider, format, arg));
        }

        public static TextWriter Synchronized(TextWriter writer)
        {
            ArgumentNullException.ThrowIfNull(writer);
            return writer is SyncTextWriter ? writer : new SyncTextWriter(writer);
        }

        public virtual Task WriteAsync(char value) =>
            Task.StartOnPool(static state =>
            {
                var t = (Tuple<TextWriter, char>)state;
                t.Item1.Write(t.Item2);
            }, new Tuple<TextWriter, char>(this, value), CancellationToken.None);

        public virtual Task WriteAsync(string value) =>
            Task.StartOnPool(static state =>
            {
                var t = (Tuple<TextWriter, string>)state;
                t.Item1.Write(t.Item2);
            }, new Tuple<TextWriter, string>(this, value), CancellationToken.None);

        public Task WriteAsync(char[] buffer)
        {
            if (buffer == null)
            {
                return Task.CompletedTask;
            }

            return WriteAsync(buffer, 0, buffer.Length);
        }

        public virtual Task WriteAsync(char[] buffer, int index, int count) =>
            Task.StartOnPool(static state =>
            {
                var t = (Tuple<TextWriter, char[], int, int>)state;
                t.Item1.Write(t.Item2, t.Item3, t.Item4);
            }, new Tuple<TextWriter, char[], int, int>(this, buffer, index, count), CancellationToken.None);

        public virtual Task WriteLineAsync(char value) =>
            Task.StartOnPool(static state =>
            {
                var t = (Tuple<TextWriter, char>)state;
                t.Item1.WriteLine(t.Item2);
            }, new Tuple<TextWriter, char>(this, value), CancellationToken.None);

        public virtual Task WriteLineAsync(string value) =>
            Task.StartOnPool(static state =>
            {
                var t = (Tuple<TextWriter, string>)state;
                t.Item1.WriteLine(t.Item2);
            }, new Tuple<TextWriter, string>(this, value), CancellationToken.None);

        public Task WriteLineAsync(char[] buffer)
        {
            if (buffer == null)
            {
                return WriteLineAsync();
            }

            return WriteLineAsync(buffer, 0, buffer.Length);
        }

        public virtual Task WriteLineAsync(char[] buffer, int index, int count) =>
            Task.StartOnPool(static state =>
            {
                var t = (Tuple<TextWriter, char[], int, int>)state;
                t.Item1.WriteLine(t.Item2, t.Item3, t.Item4);
            }, new Tuple<TextWriter, char[], int, int>(this, buffer, index, count), CancellationToken.None);

        public virtual Task WriteLineAsync()
        {
            return WriteAsync(CoreNewLine);
        }

        public virtual Task FlushAsync()
        {
            return Task.StartOnPool(static state => ((TextWriter)state).Flush(), this, CancellationToken.None);
        }

        private sealed class NullTextWriter : TextWriter
        {
            internal NullTextWriter()
            {
            }

            public override IFormatProvider FormatProvider => CultureInfo.InvariantCulture;

            public override Encoding Encoding => Encoding.Unicode;

            public override string NewLine
            {
                get => base.NewLine;
                set
                {
                }
            }

            public override void Write(char value)
            {
            }

            public override void Write(char[] buffer, int index, int count)
            {
            }

            public override void Write(string value)
            {
            }

            public override void WriteLine()
            {
            }

            public override void WriteLine(string value)
            {
            }

            public override void WriteLine(object value)
            {
            }
            public override Task WriteAsync(char value) => Task.CompletedTask;

            public override Task WriteAsync(string value) => Task.CompletedTask;

            public override Task WriteAsync(char[] buffer, int index, int count) => Task.CompletedTask;

            public override Task WriteLineAsync(char value) => Task.CompletedTask;

            public override Task WriteLineAsync(string value) => Task.CompletedTask;

            public override Task WriteLineAsync(char[] buffer, int index, int count) => Task.CompletedTask;

            public override Task WriteLineAsync() => Task.CompletedTask;

            public override Task FlushAsync() => Task.CompletedTask;
        }

        // Every member runs under a lock on the wrapper, as .NET's SyncTextWriter does with synchronized methods.
        private sealed class SyncTextWriter : TextWriter
        {
            private readonly TextWriter _out;

            internal SyncTextWriter(TextWriter t)
            {
                _out = t;
            }

            public override Encoding Encoding => _out.Encoding;

            public override IFormatProvider FormatProvider => _out.FormatProvider;

            public override string NewLine
            {
                get
                {
                    lock (this)
                    {
                        return _out.NewLine;
                    }
                }
                set
                {
                    lock (this)
                    {
                        _out.NewLine = value;
                    }
                }
            }

            protected override void Dispose(bool disposing)
            {
                if (disposing)
                {
                    lock (this)
                    {
                        ((IDisposable)_out).Dispose();
                    }
                }
            }

            public override void Close()
            {
                lock (this)
                {
                    _out.Close();
                }
            }

            public override void Flush()
            {
                lock (this)
                {
                    _out.Flush();
                }
            }

            public override void Write(char value)
            {
                lock (this)
                {
                    _out.Write(value);
                }
            }

            public override void Write(char[] buffer)
            {
                lock (this)
                {
                    _out.Write(buffer);
                }
            }

            public override void Write(char[] buffer, int index, int count)
            {
                lock (this)
                {
                    _out.Write(buffer, index, count);
                }
            }

            public override void Write(bool value)
            {
                lock (this)
                {
                    _out.Write(value);
                }
            }

            public override void Write(int value)
            {
                lock (this)
                {
                    _out.Write(value);
                }
            }

            public override void Write(uint value)
            {
                lock (this)
                {
                    _out.Write(value);
                }
            }

            public override void Write(long value)
            {
                lock (this)
                {
                    _out.Write(value);
                }
            }

            public override void Write(ulong value)
            {
                lock (this)
                {
                    _out.Write(value);
                }
            }

            public override void Write(float value)
            {
                lock (this)
                {
                    _out.Write(value);
                }
            }

            public override void Write(decimal value)
            {
                lock (this)
                {
                    _out.Write(value);
                }
            }

            public override void Write(double value)
            {
                lock (this)
                {
                    _out.Write(value);
                }
            }

            public override void Write(string value)
            {
                lock (this)
                {
                    _out.Write(value);
                }
            }

            public override void Write(object value)
            {
                lock (this)
                {
                    _out.Write(value);
                }
            }

            public override void Write(StringBuilder value)
            {
                lock (this)
                {
                    _out.Write(value);
                }
            }

            public override void Write(string format, object arg0)
            {
                lock (this)
                {
                    _out.Write(format, arg0);
                }
            }

            public override void Write(string format, object arg0, object arg1)
            {
                lock (this)
                {
                    _out.Write(format, arg0, arg1);
                }
            }

            public override void Write(string format, object arg0, object arg1, object arg2)
            {
                lock (this)
                {
                    _out.Write(format, arg0, arg1, arg2);
                }
            }

            public override void Write(string format, params object[] arg)
            {
                lock (this)
                {
                    _out.Write(format, arg);
                }
            }

            public override void WriteLine()
            {
                lock (this)
                {
                    _out.WriteLine();
                }
            }

            public override void WriteLine(char value)
            {
                lock (this)
                {
                    _out.WriteLine(value);
                }
            }

            public override void WriteLine(char[] value)
            {
                lock (this)
                {
                    _out.WriteLine(value);
                }
            }

            public override void WriteLine(bool value)
            {
                lock (this)
                {
                    _out.WriteLine(value);
                }
            }

            public override void WriteLine(int value)
            {
                lock (this)
                {
                    _out.WriteLine(value);
                }
            }

            public override void WriteLine(uint value)
            {
                lock (this)
                {
                    _out.WriteLine(value);
                }
            }

            public override void WriteLine(long value)
            {
                lock (this)
                {
                    _out.WriteLine(value);
                }
            }

            public override void WriteLine(ulong value)
            {
                lock (this)
                {
                    _out.WriteLine(value);
                }
            }

            public override void WriteLine(float value)
            {
                lock (this)
                {
                    _out.WriteLine(value);
                }
            }

            public override void WriteLine(decimal value)
            {
                lock (this)
                {
                    _out.WriteLine(value);
                }
            }

            public override void WriteLine(double value)
            {
                lock (this)
                {
                    _out.WriteLine(value);
                }
            }

            public override void WriteLine(string value)
            {
                lock (this)
                {
                    _out.WriteLine(value);
                }
            }

            public override void WriteLine(object value)
            {
                lock (this)
                {
                    _out.WriteLine(value);
                }
            }

            public override void WriteLine(StringBuilder value)
            {
                lock (this)
                {
                    _out.WriteLine(value);
                }
            }

            public override void WriteLine(char[] buffer, int index, int count)
            {
                lock (this)
                {
                    _out.WriteLine(buffer, index, count);
                }
            }

            public override void WriteLine(string format, object arg0)
            {
                lock (this)
                {
                    _out.WriteLine(format, arg0);
                }
            }

            public override void WriteLine(string format, object arg0, object arg1)
            {
                lock (this)
                {
                    _out.WriteLine(format, arg0, arg1);
                }
            }

            public override void WriteLine(string format, object arg0, object arg1, object arg2)
            {
                lock (this)
                {
                    _out.WriteLine(format, arg0, arg1, arg2);
                }
            }

            public override void WriteLine(string format, params object[] arg)
            {
                lock (this)
                {
                    _out.WriteLine(format, arg);
                }
            }

            // The async members run at once under the lock, as .NET's SyncTextWriter does.
            public override Task WriteAsync(char value)
            {
                Write(value);
                return Task.CompletedTask;
            }

            public override Task WriteAsync(string value)
            {
                Write(value);
                return Task.CompletedTask;
            }

            public override Task WriteAsync(char[] buffer, int index, int count)
            {
                Write(buffer, index, count);
                return Task.CompletedTask;
            }

            public override Task WriteLineAsync(char value)
            {
                WriteLine(value);
                return Task.CompletedTask;
            }

            public override Task WriteLineAsync()
            {
                WriteLine();
                return Task.CompletedTask;
            }

            public override Task WriteLineAsync(string value)
            {
                WriteLine(value);
                return Task.CompletedTask;
            }

            public override Task WriteLineAsync(char[] buffer, int index, int count)
            {
                WriteLine(buffer, index, count);
                return Task.CompletedTask;
            }

            public override Task FlushAsync()
            {
                Flush();
                return Task.CompletedTask;
            }
        }
    }
}

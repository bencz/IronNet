// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/IO/StringWriter.cs
// (adapted for IronNet: no span members).

using System.Globalization;
using System.Text;
using System.Threading.Tasks;

namespace System.IO
{
    public class StringWriter : TextWriter
    {
        private static UnicodeEncoding s_encoding;

        private readonly StringBuilder _sb;
        private bool _isOpen;

        public StringWriter()
            : this(new StringBuilder(), CultureInfo.CurrentCulture)
        {
        }

        public StringWriter(IFormatProvider formatProvider)
            : this(new StringBuilder(), formatProvider)
        {
        }

        public StringWriter(StringBuilder sb)
            : this(sb, CultureInfo.CurrentCulture)
        {
        }

        public StringWriter(StringBuilder sb, IFormatProvider formatProvider)
            : base(formatProvider)
        {
            ArgumentNullException.ThrowIfNull(sb);
            _sb = sb;
            _isOpen = true;
        }

        public override void Close()
        {
            Dispose(true);
        }

        protected override void Dispose(bool disposing)
        {
            _isOpen = false;
            base.Dispose(disposing);
        }

        public override Encoding Encoding => s_encoding ?? (s_encoding = new UnicodeEncoding(false, false));

        public virtual StringBuilder GetStringBuilder()
        {
            return _sb;
        }

        private void EnsureOpen()
        {
            if (!_isOpen)
            {
                throw new ObjectDisposedException(null, SR.ObjectDisposed_WriterClosed);
            }
        }

        public override void Write(char value)
        {
            EnsureOpen();
            _sb.Append(value);
        }

        public override void Write(char[] buffer, int index, int count)
        {
            ArgumentNullException.ThrowIfNull(buffer);
            ArgumentOutOfRangeException.ThrowIfNegative(index);
            ArgumentOutOfRangeException.ThrowIfNegative(count);
            if (buffer.Length - index < count)
            {
                throw new ArgumentException(SR.Argument_InvalidOffLen);
            }

            EnsureOpen();
            _sb.Append(buffer, index, count);
        }

        public override void Write(string value)
        {
            EnsureOpen();
            if (value != null)
            {
                _sb.Append(value);
            }
        }

        public override void Write(StringBuilder value)
        {
            if (GetType() != typeof(StringWriter))
            {
                base.Write(value);
                return;
            }

            EnsureOpen();
            _sb.Append(value);
        }

        public override void WriteLine(StringBuilder value)
        {
            if (GetType() != typeof(StringWriter))
            {
                base.WriteLine(value);
                return;
            }

            EnsureOpen();
            _sb.Append(value);
            WriteLine();
        }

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
            return Task.CompletedTask;
        }

        public override string ToString()
        {
            return _sb.ToString();
        }
    }
}

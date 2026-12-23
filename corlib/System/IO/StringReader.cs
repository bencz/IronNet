// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/IO/StringReader.cs
// (adapted for IronNet: no span members).

using System.Threading.Tasks;

namespace System.IO
{
    public class StringReader : TextReader
    {
        private string _s;
        private int _pos;

        public StringReader(string s)
        {
            ArgumentNullException.ThrowIfNull(s);
            _s = s;
        }

        public override void Close()
        {
            Dispose(true);
        }

        protected override void Dispose(bool disposing)
        {
            _s = null;
            _pos = 0;
            base.Dispose(disposing);
        }

        private string Text
        {
            get
            {
                string s = _s;
                if (s == null)
                {
                    throw new ObjectDisposedException(null, SR.ObjectDisposed_ReaderClosed);
                }
                return s;
            }
        }

        public override int Peek()
        {
            string s = Text;
            int pos = _pos;
            if ((uint)pos < (uint)s.Length)
            {
                return s[pos];
            }
            return -1;
        }

        public override int Read()
        {
            string s = Text;
            int pos = _pos;
            if ((uint)pos < (uint)s.Length)
            {
                _pos++;
                return s[pos];
            }
            return -1;
        }

        public override int Read(char[] buffer, int index, int count)
        {
            ArgumentNullException.ThrowIfNull(buffer);
            ArgumentOutOfRangeException.ThrowIfNegative(index);
            ArgumentOutOfRangeException.ThrowIfNegative(count);
            if (buffer.Length - index < count)
            {
                throw new ArgumentException(SR.Argument_InvalidOffLen);
            }

            string s = Text;
            int n = s.Length - _pos;
            if (n > 0)
            {
                if (n > count)
                {
                    n = count;
                }

                s.CopyTo(_pos, buffer, index, n);
                _pos += n;
            }

            return n;
        }

        public override string ReadToEnd()
        {
            string s = Text;
            int pos = _pos;
            _pos = s.Length;

            if (pos != 0)
            {
                s = s.Substring(pos);
            }

            return s;
        }

        public override string ReadLine()
        {
            string s = Text;
            int pos = _pos;
            if ((uint)pos >= (uint)s.Length)
            {
                return null;
            }

            int found = s.IndexOfAny(s_lineBreaks, pos);
            if (found >= 0)
            {
                string result = s.Substring(pos, found - pos);
                char ch = s[found];
                pos = found + 1;
                if (ch == '\r' && (uint)pos < (uint)s.Length && s[pos] == '\n')
                {
                    pos++;
                }

                _pos = pos;
                return result;
            }

            _pos = s.Length;
            return s.Substring(pos);
        }

        private static readonly char[] s_lineBreaks = new char[] { '\r', '\n' };

        public override Task<string> ReadLineAsync()
        {
            return Task.FromResult(ReadLine());
        }

        public override Task<string> ReadToEndAsync()
        {
            return Task.FromResult(ReadToEnd());
        }

        public override Task<int> ReadBlockAsync(char[] buffer, int index, int count)
        {
            ValidateBuffer(buffer, index, count);
            return Task.FromResult(ReadBlock(buffer, index, count));
        }

        public override Task<int> ReadAsync(char[] buffer, int index, int count)
        {
            ValidateBuffer(buffer, index, count);
            return Task.FromResult(Read(buffer, index, count));
        }
    }
}

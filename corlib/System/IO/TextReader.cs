// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/IO/TextReader.cs
// (adapted for IronNet: no span members; the asynchronous members run on the thread pool through Task.StartOnPool, in
// place of Task.Factory.StartNew).

using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace System.IO
{
    // A reader of characters; a subclass implements at least Peek and Read.
    public abstract class TextReader : MarshalByRefObject, IDisposable
    {
        public static readonly TextReader Null = new NullTextReader();

        protected TextReader()
        {
        }

        public virtual void Close()
        {
            Dispose(true);
            GC.SuppressFinalize(this);
        }

        public void Dispose()
        {
            Dispose(true);
            GC.SuppressFinalize(this);
        }

        protected virtual void Dispose(bool disposing)
        {
        }

        public virtual int Peek()
        {
            return -1;
        }

        public virtual int Read()
        {
            return -1;
        }

        public virtual int Read(char[] buffer, int index, int count)
        {
            ArgumentNullException.ThrowIfNull(buffer);
            ArgumentOutOfRangeException.ThrowIfNegative(index);
            ArgumentOutOfRangeException.ThrowIfNegative(count);
            if (buffer.Length - index < count)
            {
                throw new ArgumentException(SR.Argument_InvalidOffLen);
            }

            int n;
            for (n = 0; n < count; n++)
            {
                int ch = Read();
                if (ch == -1)
                {
                    break;
                }
                buffer[index + n] = (char)ch;
            }

            return n;
        }

        public virtual string ReadToEnd()
        {
            char[] chars = new char[4096];
            int len;
            StringBuilder sb = new StringBuilder(4096);
            while ((len = Read(chars, 0, chars.Length)) != 0)
            {
                sb.Append(chars, 0, len);
            }

            return sb.ToString();
        }

        public virtual int ReadBlock(char[] buffer, int index, int count)
        {
            int i;
            int n = 0;
            do
            {
                n += (i = Read(buffer, index + n, count - n));
            }
            while (i > 0 && n < count);

            return n;
        }

        // A line ends at "\n", "\r" or "\r\n", which is not part of the result; null at the end of the input.
        public virtual string ReadLine()
        {
            StringBuilder sb = new StringBuilder();
            while (true)
            {
                int ch = Read();
                if (ch == -1)
                {
                    break;
                }

                if (ch == '\r' || ch == '\n')
                {
                    if (ch == '\r' && Peek() == '\n')
                    {
                        Read();
                    }

                    return sb.ToString();
                }

                sb.Append((char)ch);
            }

            if (sb.Length > 0)
            {
                return sb.ToString();
            }

            return null;
        }

        public static TextReader Synchronized(TextReader reader)
        {
            ArgumentNullException.ThrowIfNull(reader);
            return reader is SyncTextReader ? reader : new SyncTextReader(reader);
        }

        public virtual Task<string> ReadLineAsync() =>
            Task.StartOnPool<string>(static state => ((TextReader)state).ReadLine(), this);

        public virtual async Task<string> ReadToEndAsync()
        {
            StringBuilder sb = new StringBuilder(4096);
            char[] chars = new char[4096];
            int len;
            while ((len = await ReadAsyncInternal(chars, 0, chars.Length).ConfigureAwait(false)) != 0)
            {
                sb.Append(chars, 0, len);
            }
            return sb.ToString();
        }

        public virtual Task<int> ReadAsync(char[] buffer, int index, int count)
        {
            ValidateBuffer(buffer, index, count);
            return ReadAsyncInternal(buffer, index, count);
        }

        // Read on the thread pool; ReadToEndAsync and ReadBlockAsync use it even when ReadAsync is overridden.
        internal virtual Task<int> ReadAsyncInternal(char[] buffer, int index, int count) =>
            Task.StartOnPool<int>(static state =>
            {
                var t = (Tuple<TextReader, char[], int, int>)state;
                return t.Item1.Read(t.Item2, t.Item3, t.Item4);
            }, new Tuple<TextReader, char[], int, int>(this, buffer, index, count));

        public virtual Task<int> ReadBlockAsync(char[] buffer, int index, int count)
        {
            ValidateBuffer(buffer, index, count);
            return ReadBlockAsyncInternal(buffer, index, count);
        }

        private async Task<int> ReadBlockAsyncInternal(char[] buffer, int index, int count)
        {
            int n = 0;
            int i;
            do
            {
                i = await ReadAsyncInternal(buffer, index + n, count - n).ConfigureAwait(false);
                n += i;
            }
            while (i > 0 && n < count);

            return n;
        }

        private protected static void ValidateBuffer(char[] buffer, int index, int count)
        {
            ArgumentNullException.ThrowIfNull(buffer);
            ArgumentOutOfRangeException.ThrowIfNegative(index);
            ArgumentOutOfRangeException.ThrowIfNegative(count);
            if (buffer.Length - index < count)
            {
                throw new ArgumentException(SR.Argument_InvalidOffLen);
            }
        }

        private sealed class NullTextReader : TextReader
        {
            public override int Read(char[] buffer, int index, int count)
            {
                return 0;
            }

            public override string ReadLine()
            {
                return null;
            }

            // As .NET's NullStreamReader: the async members complete at once, without argument checks.
            public override Task<int> ReadAsync(char[] buffer, int index, int count) => Task.FromResult(0);

            public override Task<int> ReadBlockAsync(char[] buffer, int index, int count) => Task.FromResult(0);

            public override Task<string> ReadLineAsync() => Task.FromResult<string>(null);

            public override Task<string> ReadToEndAsync() => Task.FromResult("");

            internal override Task<int> ReadAsyncInternal(char[] buffer, int index, int count) => Task.FromResult(0);
        }

        // Every member runs under a lock on the wrapper, as .NET's SyncTextReader does with synchronized methods.
        private sealed class SyncTextReader : TextReader
        {
            private readonly TextReader _in;

            internal SyncTextReader(TextReader t)
            {
                _in = t;
            }

            public override void Close()
            {
                lock (this)
                {
                    _in.Close();
                }
            }

            protected override void Dispose(bool disposing)
            {
                if (disposing)
                {
                    lock (this)
                    {
                        ((IDisposable)_in).Dispose();
                    }
                }
            }

            public override int Peek()
            {
                lock (this)
                {
                    return _in.Peek();
                }
            }

            public override int Read()
            {
                lock (this)
                {
                    return _in.Read();
                }
            }

            public override int Read(char[] buffer, int index, int count)
            {
                lock (this)
                {
                    return _in.Read(buffer, index, count);
                }
            }

            public override int ReadBlock(char[] buffer, int index, int count)
            {
                lock (this)
                {
                    return _in.ReadBlock(buffer, index, count);
                }
            }

            public override string ReadLine()
            {
                lock (this)
                {
                    return _in.ReadLine();
                }
            }

            public override string ReadToEnd()
            {
                lock (this)
                {
                    return _in.ReadToEnd();
                }
            }

            // On SyncTextReader the async members run at once, under the lock of the members they call.
            public override Task<string> ReadLineAsync() => Task.FromResult(ReadLine());

            public override Task<string> ReadToEndAsync() => Task.FromResult(ReadToEnd());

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
}

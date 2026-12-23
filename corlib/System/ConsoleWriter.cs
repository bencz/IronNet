using System.IO;
using System.Text;

namespace System
{
    // The writer behind Console.Out and Console.Error: text goes straight to the stream, in the console's output
    // encoding (UTF-8 is converted natively). Console wraps it in TextWriter.Synchronized, as .NET does.
    internal sealed class ConsoleWriter : TextWriter
    {
        private readonly int _stream;

        // A high surrogate that ended the previous write, held until the next one supplies its low half, as the
        // encoder of .NET's console StreamWriter does: the writes of an AutoFlush writer keep it, Flush flushes the
        // encoder and writes it as a lone surrogate, and it is lost when no further write or Flush follows.
        private char _pendingHighSurrogate;

        internal ConsoleWriter(int stream)
        {
            _stream = stream;
        }

        public override Encoding Encoding => Console.OutputEncoding;

        private void WriteText(string value)
        {
            if (_pendingHighSurrogate != '\0')
            {
                value = string.Concat(new string(_pendingHighSurrogate, 1), value);
                _pendingHighSurrogate = '\0';
            }

            if (char.IsHighSurrogate(value[value.Length - 1]))
            {
                _pendingHighSurrogate = value[value.Length - 1];
                value = value.Substring(0, value.Length - 1);
                if (value.Length == 0)
                {
                    return;
                }
            }

            WriteEncoded(value);
        }

        // value in the console's encoding, a lone surrogate as the encoding's replacement.
        private void WriteEncoded(string value)
        {
            Encoding encoding = Console.OutputEncoding;
            if (encoding.CodePage == Encoding.CodePageUTF8)
            {
                ConsolePal.WriteString(_stream, value);
                return;
            }

            byte[] bytes = encoding.GetBytes(value);
            ConsolePal.WriteBytes(_stream, bytes, 0, bytes.Length);
        }

        public override void Flush()
        {
            if (_pendingHighSurrogate != '\0')
            {
                string pending = new string(_pendingHighSurrogate, 1);
                _pendingHighSurrogate = '\0';
                WriteEncoded(pending);
            }
        }

        public override void Write(char value)
        {
            WriteText(new string(value, 1));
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

            if (count != 0)
            {
                WriteText(new string(buffer, index, count));
            }
        }

        public override void Write(string value)
        {
            if (!string.IsNullOrEmpty(value))
            {
                WriteText(value);
            }
        }

        public override void WriteLine(string value)
        {
            WriteText(value == null ? NewLine : string.Concat(value, NewLine));
        }
    }
}

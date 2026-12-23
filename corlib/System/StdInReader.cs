using System.IO;
using System.Text;

namespace System
{
    // The reader behind Console.In: bytes from standard input, decoded with the console's input encoding.
    internal sealed class StdInReader : TextReader
    {
        private readonly byte[] _bytes = new byte[4096];
        private char[] _chars = new char[4097];
        private int _charPos;
        private int _charLen;
        private Decoder _decoder;
        private Encoding _decoderEncoding;
        private bool _endOfInput;

        // Decodes the next chunk of input; false at the end of the input.
        private bool Fill()
        {
            while (_charPos >= _charLen)
            {
                if (_endOfInput)
                {
                    return false;
                }

                Encoding encoding = Console.InputEncoding;
                if (_decoder == null || !ReferenceEquals(_decoderEncoding, encoding))
                {
                    _decoder = encoding.GetDecoder();
                    _decoderEncoding = encoding;
                }

                int read = ConsolePal.ReadBytes(_bytes, _bytes.Length);
                _endOfInput = read == 0;
                int needed = _decoder.GetCharCount(_bytes, 0, read, _endOfInput);
                if (needed > _chars.Length)
                {
                    _chars = new char[needed];
                }
                _charLen = _decoder.GetChars(_bytes, 0, read, _chars, 0, _endOfInput);
                _charPos = 0;
            }
            return true;
        }

        public override int Peek()
        {
            return Fill() ? _chars[_charPos] : -1;
        }

        public override int Read()
        {
            return Fill() ? _chars[_charPos++] : -1;
        }

        public override string ReadLine()
        {
            if (!Fill())
            {
                return null;
            }

            StringBuilder line = null;
            while (true)
            {
                int start = _charPos;
                while (_charPos < _charLen && _chars[_charPos] != '\n' && _chars[_charPos] != '\r')
                {
                    _charPos++;
                }

                int count = _charPos - start;
                if (_charPos < _charLen)
                {
                    char terminator = _chars[_charPos++];
                    string text = line == null ? new string(_chars, start, count) : line.Append(_chars, start, count).ToString();
                    if (terminator == '\r' && Peek() == '\n')
                    {
                        _charPos++;
                    }
                    return text;
                }

                line = line ?? new StringBuilder();
                line.Append(_chars, start, count);
                if (!Fill())
                {
                    return line.ToString();
                }
            }
        }
    }
}

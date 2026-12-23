// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Text/Encoding.cs
// (adapted for IronNet: the built-in encodings share DecodeCore/EncodeCore below instead of the fallback buffers, which
// are not provided; invalid data is replaced as .NET's replacement fallbacks do, or throws for the throwing variants).

namespace System.Text
{
    public abstract class Encoding : ICloneable
    {
        internal const int CodePageUTF8 = 65001;
        internal const int CodePageASCII = 20127;
        internal const int CodePageUnicode = 1200;
        internal const int CodePageBigEndian = 1201;
        internal const int CodePageUTF32 = 12000;
        internal const int CodePageUTF32BE = 12001;
        internal const int CodePageLatin1 = 28591;

        private static Encoding s_utf8;
        private static Encoding s_ascii;
        private static Encoding s_unicode;
        private static Encoding s_bigEndianUnicode;
        private static Encoding s_utf32;
        private static Encoding s_latin1;
        private static Encoding s_default;

        private readonly int _codePage;
        internal bool _isReadOnly = true;

        protected Encoding()
            : this(0)
        {
        }

        protected Encoding(int codePage)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(codePage);
            _codePage = codePage;
        }

        public static Encoding UTF8 => s_utf8 ?? (s_utf8 = new UTF8Encoding(true));

        public static Encoding ASCII => s_ascii ?? (s_ascii = new ASCIIEncoding());

        public static Encoding Unicode => s_unicode ?? (s_unicode = new UnicodeEncoding(false, true));

        public static Encoding BigEndianUnicode => s_bigEndianUnicode ?? (s_bigEndianUnicode = new UnicodeEncoding(true, true));

        public static Encoding UTF32 => s_utf32 ?? (s_utf32 = new UTF32Encoding(false, true));

        public static Encoding Latin1 => s_latin1 ?? (s_latin1 = new Latin1Encoding());

        // .NET Core's default encoding is UTF-8 without a byte order mark.
        public static Encoding Default => s_default ?? (s_default = new UTF8Encoding(false));

        public static Encoding GetEncoding(int codepage)
        {
            if (codepage < 0 || codepage > 65535)
            {
                throw new ArgumentOutOfRangeException(nameof(codepage), SR.Format(SR.ArgumentOutOfRange_Range, 0, 65535));
            }

            switch (codepage)
            {
                case 0:
                    return Default;
                case CodePageUnicode:
                    return Unicode;
                case CodePageBigEndian:
                    return BigEndianUnicode;
                case CodePageUTF32:
                    return UTF32;
                case CodePageUTF32BE:
                    return new UTF32Encoding(true, true);
                case CodePageUTF8:
                    return UTF8;
                case CodePageASCII:
                    return ASCII;
                case CodePageLatin1:
                    return Latin1;
                default:
                    throw new NotSupportedException(SR.Format(SR.NotSupported_NoCodepageData, codepage));
            }
        }

        public static Encoding GetEncoding(string name)
        {
            ArgumentNullException.ThrowIfNull(name);

            switch (name.ToLowerInvariant())
            {
                case "utf-8":
                case "unicode-1-1-utf-8":
                case "unicode-2-0-utf-8":
                case "x-unicode11utf8":
                case "x-unicode20utf8":
                    return UTF8;
                case "utf-16":
                case "unicode":
                case "ucs-2":
                case "iso-10646-ucs-2":
                case "utf-16le":
                case "unicodefffe":
                    return name.Equals("unicodeFFFE", StringComparison.OrdinalIgnoreCase) ? BigEndianUnicode : Unicode;
                case "utf-16be":
                    return BigEndianUnicode;
                case "utf-32":
                case "utf-32le":
                    return UTF32;
                case "utf-32be":
                    return new UTF32Encoding(true, true);
                case "us-ascii":
                case "ascii":
                case "us":
                case "ansi_x3.4-1968":
                case "ansi_x3.4-1986":
                case "cp367":
                case "csascii":
                case "ibm367":
                case "iso-ir-6":
                case "iso646-us":
                case "iso_646.irv:1991":
                    return ASCII;
                case "iso-8859-1":
                case "latin1":
                case "cp819":
                case "csisolatin1":
                case "ibm819":
                case "iso-ir-100":
                case "iso8859-1":
                case "iso_8859-1":
                case "iso_8859-1:1987":
                case "l1":
                    return Latin1;
                default:
                    throw new ArgumentException(SR.Format(SR.Argument_EncodingNotSupported, name), nameof(name));
            }
        }

        public static byte[] Convert(Encoding srcEncoding, Encoding dstEncoding, byte[] bytes)
        {
            ArgumentNullException.ThrowIfNull(bytes);
            return Convert(srcEncoding, dstEncoding, bytes, 0, bytes.Length);
        }

        public static byte[] Convert(Encoding srcEncoding, Encoding dstEncoding, byte[] bytes, int index, int count)
        {
            ArgumentNullException.ThrowIfNull(srcEncoding);
            ArgumentNullException.ThrowIfNull(dstEncoding);
            ArgumentNullException.ThrowIfNull(bytes);

            return dstEncoding.GetBytes(srcEncoding.GetChars(bytes, index, count));
        }

        public virtual int CodePage => _codePage;

        public virtual string WebName => string.Empty;

        public virtual string HeaderName => WebName;

        public virtual string BodyName => WebName;

        public virtual string EncodingName => string.Empty;

        public virtual int WindowsCodePage => 1200;

        public virtual bool IsSingleByte => false;

        public bool IsReadOnly => _isReadOnly;

        public virtual bool IsBrowserDisplay => false;

        public virtual bool IsBrowserSave => false;

        public virtual bool IsMailNewsDisplay => false;

        public virtual bool IsMailNewsSave => false;

        public virtual object Clone()
        {
            Encoding clone = (Encoding)MemberwiseClone();
            clone._isReadOnly = false;
            return clone;
        }

        public virtual byte[] GetPreamble()
        {
            return Array.Empty<byte>();
        }

        public virtual int GetByteCount(char[] chars)
        {
            ArgumentNullException.ThrowIfNull(chars);
            return GetByteCount(chars, 0, chars.Length);
        }

        public virtual int GetByteCount(string s)
        {
            ArgumentNullException.ThrowIfNull(s);
            char[] chars = s.ToCharArray();
            return GetByteCount(chars, 0, chars.Length);
        }

        public abstract int GetByteCount(char[] chars, int index, int count);

        public virtual unsafe int GetByteCount(char* chars, int count)
        {
            ArgumentNullException.ThrowIfNull(chars);
            ArgumentOutOfRangeException.ThrowIfNegative(count);
            return GetByteCount(CopyToArray(chars, count), 0, count);
        }

        public virtual byte[] GetBytes(char[] chars)
        {
            ArgumentNullException.ThrowIfNull(chars);
            return GetBytes(chars, 0, chars.Length);
        }

        public virtual byte[] GetBytes(char[] chars, int index, int count)
        {
            byte[] result = new byte[GetByteCount(chars, index, count)];
            GetBytes(chars, index, count, result, 0);
            return result;
        }

        public abstract int GetBytes(char[] chars, int charIndex, int charCount, byte[] bytes, int byteIndex);

        public virtual byte[] GetBytes(string s)
        {
            ArgumentNullException.ThrowIfNull(s);
            char[] chars = s.ToCharArray();
            byte[] bytes = new byte[GetByteCount(chars, 0, chars.Length)];
            GetBytes(chars, 0, chars.Length, bytes, 0);
            return bytes;
        }

        public virtual int GetBytes(string s, int charIndex, int charCount, byte[] bytes, int byteIndex)
        {
            ArgumentNullException.ThrowIfNull(s);
            return GetBytes(s.ToCharArray(), charIndex, charCount, bytes, byteIndex);
        }

        public virtual unsafe int GetBytes(char* chars, int charCount, byte* bytes, int byteCount)
        {
            ArgumentNullException.ThrowIfNull(chars);
            ArgumentNullException.ThrowIfNull(bytes);
            ArgumentOutOfRangeException.ThrowIfNegative(charCount);
            ArgumentOutOfRangeException.ThrowIfNegative(byteCount);

            char[] charArray = CopyToArray(chars, charCount);
            byte[] byteArray = new byte[byteCount];
            int result = GetBytes(charArray, 0, charCount, byteArray, 0);
            for (int i = 0; i < result; i++)
            {
                bytes[i] = byteArray[i];
            }
            return result;
        }

        public virtual int GetCharCount(byte[] bytes)
        {
            ArgumentNullException.ThrowIfNull(bytes);
            return GetCharCount(bytes, 0, bytes.Length);
        }

        public abstract int GetCharCount(byte[] bytes, int index, int count);

        public virtual unsafe int GetCharCount(byte* bytes, int count)
        {
            ArgumentNullException.ThrowIfNull(bytes);
            ArgumentOutOfRangeException.ThrowIfNegative(count);
            return GetCharCount(CopyToArray(bytes, count), 0, count);
        }

        public virtual char[] GetChars(byte[] bytes)
        {
            ArgumentNullException.ThrowIfNull(bytes);
            return GetChars(bytes, 0, bytes.Length);
        }

        public virtual char[] GetChars(byte[] bytes, int index, int count)
        {
            char[] result = new char[GetCharCount(bytes, index, count)];
            GetChars(bytes, index, count, result, 0);
            return result;
        }

        public abstract int GetChars(byte[] bytes, int byteIndex, int byteCount, char[] chars, int charIndex);

        public virtual unsafe int GetChars(byte* bytes, int byteCount, char* chars, int charCount)
        {
            ArgumentNullException.ThrowIfNull(chars);
            ArgumentNullException.ThrowIfNull(bytes);
            ArgumentOutOfRangeException.ThrowIfNegative(byteCount);
            ArgumentOutOfRangeException.ThrowIfNegative(charCount);

            byte[] byteArray = CopyToArray(bytes, byteCount);
            char[] charArray = new char[charCount];
            int result = GetChars(byteArray, 0, byteCount, charArray, 0);
            for (int i = 0; i < result; i++)
            {
                chars[i] = charArray[i];
            }
            return result;
        }

        public virtual string GetString(byte[] bytes)
        {
            ArgumentNullException.ThrowIfNull(bytes);
            return GetString(bytes, 0, bytes.Length);
        }

        public virtual string GetString(byte[] bytes, int index, int count)
        {
            return new string(GetChars(bytes, index, count));
        }

        public unsafe string GetString(byte* bytes, int byteCount)
        {
            ArgumentNullException.ThrowIfNull(bytes);
            ArgumentOutOfRangeException.ThrowIfNegative(byteCount);
            return GetString(CopyToArray(bytes, byteCount), 0, byteCount);
        }

        public abstract int GetMaxByteCount(int charCount);

        public abstract int GetMaxCharCount(int byteCount);

        public virtual Decoder GetDecoder()
        {
            return new DefaultDecoder(this);
        }

        public virtual Encoder GetEncoder()
        {
            return new DefaultEncoder(this);
        }

        public override bool Equals(object value)
        {
            return value is Encoding that && _codePage == that._codePage;
        }

        public override int GetHashCode()
        {
            return _codePage;
        }

        private static unsafe char[] CopyToArray(char* source, int count)
        {
            char[] result = new char[count];
            for (int i = 0; i < count; i++)
            {
                result[i] = source[i];
            }
            return result;
        }

        private static unsafe byte[] CopyToArray(byte* source, int count)
        {
            byte[] result = new byte[count];
            for (int i = 0; i < count; i++)
            {
                result[i] = source[i];
            }
            return result;
        }

        // Validation shared by the array overloads of the built-in encodings, with .NET's parameter names and messages.
        internal static void ValidateCharRange(char[] chars, int index, int count)
        {
            if (chars is null)
            {
                throw new ArgumentNullException(nameof(chars), SR.ArgumentNull_Array);
            }
            if ((index | count) < 0)
            {
                throw new ArgumentOutOfRangeException(index < 0 ? nameof(index) : nameof(count), SR.ArgumentOutOfRange_NeedNonNegNum);
            }
            if (chars.Length - index < count)
            {
                throw new ArgumentOutOfRangeException(nameof(chars), SR.ArgumentOutOfRange_IndexCountBuffer);
            }
        }

        internal static void ValidateByteRange(byte[] bytes, int index, int count)
        {
            if (bytes is null)
            {
                throw new ArgumentNullException(nameof(bytes), SR.ArgumentNull_Array);
            }
            if ((index | count) < 0)
            {
                throw new ArgumentOutOfRangeException(index < 0 ? nameof(index) : nameof(count), SR.ArgumentOutOfRange_NeedNonNegNum);
            }
            if (bytes.Length - index < count)
            {
                throw new ArgumentOutOfRangeException(nameof(bytes), SR.ArgumentOutOfRange_IndexCountBuffer);
            }
        }

        internal static void ValidateGetBytes(char[] chars, int charIndex, int charCount, byte[] bytes, int byteIndex)
        {
            if (chars is null || bytes is null)
            {
                throw new ArgumentNullException(chars is null ? nameof(chars) : nameof(bytes), SR.ArgumentNull_Array);
            }
            if ((charIndex | charCount) < 0)
            {
                throw new ArgumentOutOfRangeException(charIndex < 0 ? nameof(charIndex) : nameof(charCount), SR.ArgumentOutOfRange_NeedNonNegNum);
            }
            if (chars.Length - charIndex < charCount)
            {
                throw new ArgumentOutOfRangeException(nameof(chars), SR.ArgumentOutOfRange_IndexCountBuffer);
            }
            if ((uint)byteIndex > bytes.Length)
            {
                throw new ArgumentOutOfRangeException(nameof(byteIndex), SR.ArgumentOutOfRange_IndexMustBeLessOrEqual);
            }
        }

        internal static void ValidateGetChars(byte[] bytes, int byteIndex, int byteCount, char[] chars, int charIndex)
        {
            if (bytes is null || chars is null)
            {
                throw new ArgumentNullException(bytes is null ? nameof(bytes) : nameof(chars), SR.ArgumentNull_Array);
            }
            if ((byteIndex | byteCount) < 0)
            {
                throw new ArgumentOutOfRangeException(byteIndex < 0 ? nameof(byteIndex) : nameof(byteCount), SR.ArgumentOutOfRange_NeedNonNegNum);
            }
            if (bytes.Length - byteIndex < byteCount)
            {
                throw new ArgumentOutOfRangeException(nameof(bytes), SR.ArgumentOutOfRange_IndexCountBuffer);
            }
            if ((uint)charIndex > (uint)chars.Length)
            {
                throw new ArgumentOutOfRangeException(nameof(charIndex), SR.ArgumentOutOfRange_IndexMustBeLessOrEqual);
            }
        }

        internal static int ValidateMaxCount(long count, string paramName, bool bytes)
        {
            if (count > int.MaxValue)
            {
                throw new ArgumentOutOfRangeException(paramName, bytes ? SR.ArgumentOutOfRange_GetByteCountOverflow : SR.ArgumentOutOfRange_GetCharCountOverflow);
            }
            return (int)count;
        }

        // The built-in encodings decode and encode through these two cores. DecodeCore writes to chars when it is not
        // null (else it only counts); with flush false it stops before an incomplete trailing sequence and reports the
        // bytes it used, so a Decoder can keep the rest. EncodeCore does the same for a trailing high surrogate.
        internal virtual int DecodeCore(byte[] bytes, int index, int count, char[] chars, int charIndex, bool flush, out int bytesUsed)
        {
            throw new NotSupportedException();
        }

        internal virtual int EncodeCore(char[] chars, int index, int count, byte[] bytes, int byteIndex, bool flush, out int charsUsed)
        {
            throw new NotSupportedException();
        }

        internal virtual bool HasCores => false;

        // The type names of the fallbacks .NET would use for this encoding, for the overflow messages (the fallback
        // types themselves are not implemented yet).
        internal virtual string EncoderFallbackTypeName => "System.Text.EncoderReplacementFallback";

        internal virtual string DecoderFallbackTypeName => "System.Text.DecoderReplacementFallback";

        internal void ThrowCharsOverflow()
        {
            throw new ArgumentException(SR.Format(SR.Argument_EncodingConversionOverflowChars, _codePage, DecoderFallbackTypeName), "chars");
        }

        internal void ThrowBytesOverflow()
        {
            throw new ArgumentException(SR.Format(SR.Argument_EncodingConversionOverflowBytes, _codePage, EncoderFallbackTypeName), "bytes");
        }

        // Appends one decoded char, checking the room when writing.
        internal void PutChar(char[] chars, ref int position, char value)
        {
            if (chars != null)
            {
                if (position >= chars.Length)
                {
                    ThrowCharsOverflow();
                }
                chars[position] = value;
            }
            position++;
        }

        internal void PutByte(byte[] bytes, ref int position, int value)
        {
            if (bytes != null)
            {
                if (position >= bytes.Length)
                {
                    ThrowBytesOverflow();
                }
                bytes[position] = (byte)value;
            }
            position++;
        }

        internal static string FormatBytes(byte[] bytes, int index, int count)
        {
            StringBuilder text = new StringBuilder();
            for (int i = 0; i < count; i++)
            {
                text.Append('[');
                text.Append(HexDigit(bytes[index + i] >> 4));
                text.Append(HexDigit(bytes[index + i] & 0xF));
                text.Append(']');
            }
            return text.ToString();
        }

        private static char HexDigit(int value)
        {
            return (char)(value < 10 ? '0' + value : 'A' + value - 10);
        }

        internal static DecoderFallbackException InvalidBytes(byte[] bytes, int index, int count, int position)
        {
            byte[] unknown = new byte[count];
            Array.Copy(bytes, index, unknown, 0, count);
            return new DecoderFallbackException(SR.Format(SR.Argument_InvalidCodePageBytesIndex, FormatBytes(bytes, index, count), position), unknown, position);
        }

        internal static EncoderFallbackException InvalidChar(char value, int position)
        {
            return new EncoderFallbackException(SR.Format(SR.Argument_InvalidCodePageConversionIndex, (int)value, position), value, position);
        }
    }
}

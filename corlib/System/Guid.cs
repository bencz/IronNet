// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Guid.cs and
// Guid.Unix.cs
// (adapted for IronNet: the string members of the .NET Standard 2.0 contract and the comparison operators; parsing
// assigns the fields from the hexadecimal digits instead of writing the bytes of an overlapping GuidResult, so it
// does not depend on the host's byte order; the span, UTF-8, version 7 and big-endian byte members are left out;
// NewGuid draws its random bytes from Interop.GetRandomBytes).

namespace System
{
    public struct Guid : IFormattable, IComparable, IComparable<Guid>, IEquatable<Guid>
    {
        private const byte Variant10xxMask = 0xC0;
        private const byte Variant10xxValue = 0x80;

        private const ushort VersionMask = 0xF000;
        private const ushort Version4Value = 0x4000;

        public static readonly Guid Empty;

        private readonly int _a;
        private readonly short _b;
        private readonly short _c;
        private readonly byte _d;
        private readonly byte _e;
        private readonly byte _f;
        private readonly byte _g;
        private readonly byte _h;
        private readonly byte _i;
        private readonly byte _j;
        private readonly byte _k;

        // Creates a new guid from an array of bytes: a, b and c little-endian, then the eight bytes d to k.
        public Guid(byte[] b)
        {
            ArgumentNullException.ThrowIfNull(b);
            if (b.Length != 16)
            {
                ThrowGuidArrayCtorArgumentException();
            }

            _a = b[0] | (b[1] << 8) | (b[2] << 16) | (b[3] << 24);
            _b = (short)(b[4] | (b[5] << 8));
            _c = (short)(b[6] | (b[7] << 8));
            _d = b[8];
            _e = b[9];
            _f = b[10];
            _g = b[11];
            _h = b[12];
            _i = b[13];
            _j = b[14];
            _k = b[15];
        }

        private static void ThrowGuidArrayCtorArgumentException()
        {
            throw new ArgumentException(SR.Format(SR.Arg_GuidArrayCtor, "16"), "b");
        }

        public Guid(uint a, ushort b, ushort c, byte d, byte e, byte f, byte g, byte h, byte i, byte j, byte k)
        {
            _a = (int)a;
            _b = (short)b;
            _c = (short)c;
            _d = d;
            _e = e;
            _f = f;
            _g = g;
            _h = h;
            _i = i;
            _j = j;
            _k = k;
        }

        // Creates a new GUID initialized to the value represented by the arguments.
        public Guid(int a, short b, short c, byte[] d)
        {
            ArgumentNullException.ThrowIfNull(d);

            if (d.Length != 8)
            {
                throw new ArgumentException(SR.Format(SR.Arg_GuidArrayCtor, "8"), nameof(d));
            }

            _a = a;
            _b = b;
            _c = c;
            _d = d[0];
            _e = d[1];
            _f = d[2];
            _g = d[3];
            _h = d[4];
            _i = d[5];
            _j = d[6];
            _k = d[7];
        }

        // Creates a new GUID initialized to the value represented by the
        // arguments.  The bytes are specified like this to avoid endianness issues.
        public Guid(int a, short b, short c, byte d, byte e, byte f, byte g, byte h, byte i, byte j, byte k)
        {
            _a = a;
            _b = b;
            _c = c;
            _d = d;
            _e = e;
            _f = f;
            _g = g;
            _h = h;
            _i = i;
            _j = j;
            _k = k;
        }

        private enum GuidParseThrowStyle : byte
        {
            None = 0,
            All = 1,
            AllButOverflow = 2
        }

        private enum ParseFailure
        {
            Format_ExtraJunkAtEnd,
            Format_GuidBraceAfterLastNumber,
            Format_GuidBrace,
            Format_GuidComma,
            Format_GuidDashes,
            Format_GuidEndBrace,
            Format_GuidHexPrefix,
            Format_GuidInvalidChar,
            Format_GuidInvLen,
            Format_GuidUnrecognized,
            Overflow_Byte,
            Overflow_UInt32,
        }

        // This will store the result of the parsing. And it will eventually be used to construct a Guid instance.
        private struct GuidResult
        {
            internal uint _a;
            internal ushort _b;
            internal ushort _c;
            internal byte[] _defghijk;

            private readonly GuidParseThrowStyle _throwStyle;

            internal GuidResult(GuidParseThrowStyle canThrow) : this()
            {
                _throwStyle = canThrow;
                _defghijk = new byte[8];
            }

            internal readonly void SetFailure(ParseFailure failureKind)
            {
                if (_throwStyle == GuidParseThrowStyle.None)
                {
                    return;
                }

                if (failureKind == ParseFailure.Overflow_UInt32 && _throwStyle == GuidParseThrowStyle.All)
                {
                    throw new OverflowException(SR.Overflow_UInt32);
                }

                throw new FormatException(failureKind switch
                {
                    ParseFailure.Format_ExtraJunkAtEnd => SR.Format_ExtraJunkAtEnd,
                    ParseFailure.Format_GuidBraceAfterLastNumber => SR.Format_GuidBraceAfterLastNumber,
                    ParseFailure.Format_GuidBrace => SR.Format_GuidBrace,
                    ParseFailure.Format_GuidComma => SR.Format_GuidComma,
                    ParseFailure.Format_GuidDashes => SR.Format_GuidDashes,
                    ParseFailure.Format_GuidEndBrace => SR.Format_GuidEndBrace,
                    ParseFailure.Format_GuidHexPrefix => SR.Format_GuidHexPrefix,
                    ParseFailure.Format_GuidInvalidChar => SR.Format_GuidInvalidChar,
                    ParseFailure.Format_GuidInvLen => SR.Format_GuidInvLen,
                    _ => SR.Format_GuidUnrecognized
                });
            }

            public readonly Guid ToGuid()
            {
                byte[] b = _defghijk;
                return new Guid(_a, _b, _c, b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7]);
            }
        }

        // Creates a new guid based on the value in the string.  The value is made up
        // of hex digits speared by the dash ("-"). The string may begin and end with
        // brackets ("{", "}").
        //
        // The string must be of the form dddddddd-dddd-dddd-dddd-dddddddddddd. where
        // d is a hex digit. (That is 8 hex digits, followed by 4, then 4, then 4,
        // then 12) such as: "CA761232-ED42-11CE-BACD-00AA0057B223"
        public Guid(string g)
        {
            ArgumentNullException.ThrowIfNull(g);

            var result = new GuidResult(GuidParseThrowStyle.All);
            TryParseGuid(g, ref result);

            this = result.ToGuid();
        }

        public static Guid Parse(string input)
        {
            ArgumentNullException.ThrowIfNull(input);

            var result = new GuidResult(GuidParseThrowStyle.AllButOverflow);
            TryParseGuid(input, ref result);

            return result.ToGuid();
        }

        public static bool TryParse(string input, out Guid result)
        {
            if (input == null)
            {
                result = default;
                return false;
            }

            var parseResult = new GuidResult(GuidParseThrowStyle.None);
            if (TryParseGuid(input, ref parseResult))
            {
                result = parseResult.ToGuid();
                return true;
            }
            else
            {
                result = default;
                return false;
            }
        }

        public static Guid ParseExact(string input, string format)
        {
            ArgumentNullException.ThrowIfNull(input);
            ArgumentNullException.ThrowIfNull(format);

            if (format.Length != 1)
            {
                // all acceptable format strings are of length 1
                ThrowBadGuidFormatSpecification();
            }

            input = input.Trim();

            var result = new GuidResult(GuidParseThrowStyle.AllButOverflow);
            switch ((char)(format[0] | 0x20))
            {
                case 'd': TryParseExactD(input, ref result); break;
                case 'n': TryParseExactN(input, ref result); break;
                case 'b': TryParseExactB(input, ref result); break;
                case 'p': TryParseExactP(input, ref result); break;
                case 'x': TryParseExactX(input, ref result); break;
                default: throw new FormatException(SR.Format_InvalidGuidFormatSpecification);
            }
            return result.ToGuid();
        }

        public static bool TryParseExact(string input, string format, out Guid result)
        {
            if (input == null || format == null || format.Length != 1 || input.Length < 32) // Minimal length we can parse ('N' format)
            {
                result = default;
                return false;
            }

            input = input.Trim();

            var parseResult = new GuidResult(GuidParseThrowStyle.None);
            bool success = (format[0] | 0x20) switch
            {
                'd' => TryParseExactD(input, ref parseResult),
                'n' => TryParseExactN(input, ref parseResult),
                'b' => TryParseExactB(input, ref parseResult),
                'p' => TryParseExactP(input, ref parseResult),
                'x' => TryParseExactX(input, ref parseResult),
                _ => false
            };

            if (success)
            {
                result = parseResult.ToGuid();
                return true;
            }
            else
            {
                result = default;
                return false;
            }
        }

        private static bool TryParseGuid(string guidString, ref GuidResult result)
        {
            guidString = guidString.Trim(); // Remove whitespace from beginning and end

            if (guidString.Length < 32) // Minimal length we can parse ('N' format)
            {
                result.SetFailure(ParseFailure.Format_GuidUnrecognized);
                return false;
            }

            return guidString[0] switch
            {
                '(' => TryParseExactP(guidString, ref result),
                '{' => guidString[9] == '-' ?
                        TryParseExactB(guidString, ref result) :
                        TryParseExactX(guidString, ref result),
                _ => guidString[8] == '-' ?
                        TryParseExactD(guidString, ref result) :
                        TryParseExactN(guidString, ref result),
            };
        }

        private static bool TryParseExactB(string guidString, ref GuidResult result)
        {
            // e.g. "{d85b1407-351d-4694-9392-03acc5870eb1}"

            if (guidString.Length != 38 || guidString[0] != '{' || guidString[37] != '}')
            {
                result.SetFailure(ParseFailure.Format_GuidInvLen);
                return false;
            }

            return TryParseExactD(guidString.Substring(1, 36), ref result);
        }

        private static bool TryParseExactD(string guidString, ref GuidResult result)
        {
            // e.g. "d85b1407-351d-4694-9392-03acc5870eb1"

            if (guidString.Length != 36 || guidString[8] != '-' || guidString[13] != '-' || guidString[18] != '-' || guidString[23] != '-')
            {
                result.SetFailure(guidString.Length != 36 ? ParseFailure.Format_GuidInvLen : ParseFailure.Format_GuidDashes);
                return false;
            }

            int invalidIfNegative = 0;
            uint a = DecodeHex(guidString, 0, 8, ref invalidIfNegative);
            uint b = DecodeHex(guidString, 9, 4, ref invalidIfNegative);
            uint c = DecodeHex(guidString, 14, 4, ref invalidIfNegative);
            uint de = DecodeHex(guidString, 19, 4, ref invalidIfNegative);
            uint fghi = DecodeHex(guidString, 24, 8, ref invalidIfNegative);
            uint jk = DecodeHex(guidString, 32, 4, ref invalidIfNegative);

            if (invalidIfNegative >= 0)
            {
                result._a = a;
                result._b = (ushort)b;
                result._c = (ushort)c;
                SetBytes(result._defghijk, 0, de, 2);
                SetBytes(result._defghijk, 2, fghi, 4);
                SetBytes(result._defghijk, 6, jk, 2);
                return true;
            }

            // The 'D' format has some undesirable behavior leftover from its original implementation:
            // - Components may begin with "0x" and/or "+", but the expected length of each component
            //   needs to include those prefixes, e.g. a four digit component could be "1234" or
            //   "0x34" or "+0x4" or "+234", but not "0x1234" nor "+1234" nor "+0x1234".
            // - "0X" is valid instead of "0x"
            // We continue to support these but expect them to be incredibly rare.  As such, we
            // optimize for correctly formed strings where all the digits are valid hex, and only
            // fall back to supporting these other forms if parsing fails.
            if (guidString.IndexOfAny(new[] { 'X', 'x', '+' }) >= 0 && TryCompatParsing(guidString, ref result))
            {
                return true;
            }

            result.SetFailure(ParseFailure.Format_GuidInvalidChar);
            return false;

            static bool TryCompatParsing(string guidString, ref GuidResult result)
            {
                if (TryParseHex(guidString.Substring(0, 8), out result._a) && // _a
                    TryParseHex(guidString.Substring(9, 4), out uint uintTmp)) // _b
                {
                    result._b = (ushort)uintTmp;
                    if (TryParseHex(guidString.Substring(14, 4), out uintTmp)) // _c
                    {
                        result._c = (ushort)uintTmp;
                        if (TryParseHex(guidString.Substring(19, 4), out uintTmp)) // _d, _e
                        {
                            SetBytes(result._defghijk, 0, (ushort)uintTmp, 2);
                            if (TryParseHex(guidString.Substring(24, 4), out uintTmp)) // _f, _g
                            {
                                SetBytes(result._defghijk, 2, (ushort)uintTmp, 2);

                                // Unlike the other components, this one never allowed 0x or +, so we can parse it as straight hex.
                                int invalid = 0;
                                uintTmp = DecodeHex(guidString, 28, 8, ref invalid); // _h, _i, _j, _k
                                if (invalid >= 0)
                                {
                                    SetBytes(result._defghijk, 4, uintTmp, 4);
                                    return true;
                                }
                            }
                        }
                    }
                }

                return false;
            }
        }

        private static bool TryParseExactN(string guidString, ref GuidResult result)
        {
            // e.g. "d85b1407351d4694939203acc5870eb1"

            if (guidString.Length != 32)
            {
                result.SetFailure(ParseFailure.Format_GuidInvLen);
                return false;
            }

            int invalidIfNegative = 0;
            uint a = DecodeHex(guidString, 0, 8, ref invalidIfNegative);
            uint b = DecodeHex(guidString, 8, 4, ref invalidIfNegative);
            uint c = DecodeHex(guidString, 12, 4, ref invalidIfNegative);
            uint defg = DecodeHex(guidString, 16, 8, ref invalidIfNegative);
            uint hijk = DecodeHex(guidString, 24, 8, ref invalidIfNegative);

            if (invalidIfNegative >= 0)
            {
                result._a = a;
                result._b = (ushort)b;
                result._c = (ushort)c;
                SetBytes(result._defghijk, 0, defg, 4);
                SetBytes(result._defghijk, 4, hijk, 4);
                return true;
            }

            result.SetFailure(ParseFailure.Format_GuidInvalidChar);
            return false;
        }

        private static bool TryParseExactP(string guidString, ref GuidResult result)
        {
            // e.g. "(d85b1407-351d-4694-9392-03acc5870eb1)"

            if (guidString.Length != 38 || guidString[0] != '(' || guidString[37] != ')')
            {
                result.SetFailure(ParseFailure.Format_GuidInvLen);
                return false;
            }

            return TryParseExactD(guidString.Substring(1, 36), ref result);
        }

        private static bool TryParseExactX(string guidString, ref GuidResult result)
        {
            // e.g. "{0xd85b1407,0x351d,0x4694,{0x93,0x92,0x03,0xac,0xc5,0x87,0x0e,0xb1}}"

            // Compat notes due to the previous implementation's implementation details.
            // - Each component need not be the full expected number of digits.
            // - Each component may contain any number of leading 0s
            // - The "short" components are parsed as 32-bits and only considered to overflow if they'd overflow 32 bits.
            // - The "byte" components are parsed as 32-bits and are considered to overflow if they'd overflow 8 bits,
            //   but for the Guid ctor, whether they overflow 8 bits or 32 bits results in differing exceptions.
            // - Components may begin with "0x", "0x+", even "0x+0x".
            // - "0X" is valid instead of "0x"

            // Eat all of the whitespace.  Unlike the other forms, X allows for any amount of whitespace
            // anywhere, not just at the beginning and end.
            guidString = EatAllWhitespace(guidString);

            // Check for leading '{'
            if (guidString.Length == 0 || guidString[0] != '{')
            {
                result.SetFailure(ParseFailure.Format_GuidBrace);
                return false;
            }

            // Check for '0x'
            if (!IsHexPrefix(guidString, 1))
            {
                result.SetFailure(ParseFailure.Format_GuidHexPrefix);
                return false;
            }

            // Find the end of this hex number (since it is not fixed length)
            int numStart = 3;
            int numLen = IndexOf(guidString, numStart, ',');
            if (numLen <= 0)
            {
                result.SetFailure(ParseFailure.Format_GuidComma);
                return false;
            }

            bool overflow = false;
            if (!TryParseHex(guidString.Substring(numStart, numLen), out result._a, ref overflow) || overflow)
            {
                result.SetFailure(overflow ? ParseFailure.Overflow_UInt32 : ParseFailure.Format_GuidInvalidChar);
                return false;
            }

            // Check for '0x'
            if (!IsHexPrefix(guidString, numStart + numLen + 1))
            {
                result.SetFailure(ParseFailure.Format_GuidHexPrefix);
                return false;
            }
            // +3 to get by ',0x'
            numStart = numStart + numLen + 3;
            numLen = IndexOf(guidString, numStart, ',');
            if (numLen <= 0)
            {
                result.SetFailure(ParseFailure.Format_GuidComma);
                return false;
            }

            // Read in the number
            if (!TryParseHex(guidString.Substring(numStart, numLen), out result._b, ref overflow) || overflow)
            {
                result.SetFailure(overflow ? ParseFailure.Overflow_UInt32 : ParseFailure.Format_GuidInvalidChar);
                return false;
            }

            // Check for '0x'
            if (!IsHexPrefix(guidString, numStart + numLen + 1))
            {
                result.SetFailure(ParseFailure.Format_GuidHexPrefix);
                return false;
            }
            // +3 to get by ',0x'
            numStart = numStart + numLen + 3;
            numLen = IndexOf(guidString, numStart, ',');
            if (numLen <= 0)
            {
                result.SetFailure(ParseFailure.Format_GuidComma);
                return false;
            }

            // Read in the number
            if (!TryParseHex(guidString.Substring(numStart, numLen), out result._c, ref overflow) || overflow)
            {
                result.SetFailure(overflow ? ParseFailure.Overflow_UInt32 : ParseFailure.Format_GuidInvalidChar);
                return false;
            }

            // Check for '{'
            if ((uint)guidString.Length <= (uint)(numStart + numLen + 1) || guidString[numStart + numLen + 1] != '{')
            {
                result.SetFailure(ParseFailure.Format_GuidBrace);
                return false;
            }

            // Prepare for loop
            numLen++;
            for (int i = 0; i < 8; i++)
            {
                // Check for '0x'
                if (!IsHexPrefix(guidString, numStart + numLen + 1))
                {
                    result.SetFailure(ParseFailure.Format_GuidHexPrefix);
                    return false;
                }

                // +3 to get by ',0x' or '{0x' for first case
                numStart = numStart + numLen + 3;

                // Calculate number length
                if (i < 7)  // first 7 cases
                {
                    numLen = IndexOf(guidString, numStart, ',');
                    if (numLen <= 0)
                    {
                        result.SetFailure(ParseFailure.Format_GuidComma);
                        return false;
                    }
                }
                else // last case ends with '}', not ','
                {
                    numLen = IndexOf(guidString, numStart, '}');
                    if (numLen <= 0)
                    {
                        result.SetFailure(ParseFailure.Format_GuidBraceAfterLastNumber);
                        return false;
                    }
                }

                // Read in the number
                if (!TryParseHex(guidString.Substring(numStart, numLen), out uint byteVal, ref overflow) || overflow || byteVal > byte.MaxValue)
                {
                    // The previous implementation had some odd inconsistencies, which are carried forward here.
                    // The byte values in the X format are treated as integers with regards to overflow, so
                    // a "byte" value like 0xddd in Guid's ctor results in a FormatException but 0xddddddddd results
                    // in OverflowException.
                    result.SetFailure(
                        overflow ? ParseFailure.Overflow_UInt32 :
                        byteVal > byte.MaxValue ? ParseFailure.Overflow_Byte :
                        ParseFailure.Format_GuidInvalidChar);
                    return false;
                }
                result._defghijk[i] = (byte)byteVal;
            }

            // Check for last '}'
            if (numStart + numLen + 1 >= guidString.Length || guidString[numStart + numLen + 1] != '}')
            {
                result.SetFailure(ParseFailure.Format_GuidEndBrace);
                return false;
            }

            // Check if we have extra characters at the end
            if (numStart + numLen + 1 != guidString.Length - 1)
            {
                result.SetFailure(ParseFailure.Format_ExtraJunkAtEnd);
                return false;
            }

            return true;
        }

        // The distance from start to the next value, or -1 (the IndexOf of the span starting at start).
        private static int IndexOf(string text, int start, char value)
        {
            if (start > text.Length)
            {
                return -1;
            }
            int index = text.IndexOf(value, start);
            return index < 0 ? -1 : index - start;
        }

        // The hexadecimal value of count characters at start; invalidIfNegative turns negative for a non-hex one.
        private static uint DecodeHex(string text, int start, int count, ref int invalidIfNegative)
        {
            uint value = 0;
            for (int i = 0; i < count; i++)
            {
                int digit = HexValue(text[start + i]);
                if (digit < 0)
                {
                    invalidIfNegative = -1;
                }
                value = (value << 4) | (uint)(digit & 0xF);
            }
            return value;
        }

        // Stores the count low bytes of value, most significant first, at index.
        private static void SetBytes(byte[] bytes, int index, uint value, int count)
        {
            for (int i = count - 1; i >= 0; i--)
            {
                bytes[index + i] = (byte)value;
                value >>= 8;
            }
        }

        private static int HexValue(char c)
        {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        }

        private static bool TryParseHex(string guidString, out ushort result, ref bool overflow)
        {
            bool success = TryParseHex(guidString, out uint tmp, ref overflow);
            result = (ushort)tmp;
            return success;
        }

        private static bool TryParseHex(string guidString, out uint result)
        {
            bool overflowIgnored = false;
            return TryParseHex(guidString, out result, ref overflowIgnored);
        }

        private static bool TryParseHex(string guidString, out uint result, ref bool overflow)
        {
            int start = 0;
            if (guidString.Length > 0)
            {
                if (guidString[0] == '+')
                {
                    start = 1;
                }

                if (guidString.Length - start > 1 && guidString[start] == '0' && (guidString[start + 1] | 0x20) == 'x')
                {
                    start += 2;
                }
            }

            // Skip past leading 0s.
            int i = start;
            for (; i < guidString.Length && guidString[i] == '0'; i++) ;

            int processedDigits = 0;
            uint tmp = 0;
            for (; i < guidString.Length; i++)
            {
                int numValue = HexValue(guidString[i]);
                if (numValue < 0)
                {
                    if (processedDigits > 8) overflow = true;
                    result = 0;
                    return false;
                }
                tmp = (tmp * 16) + (uint)numValue;
                processedDigits++;
            }

            if (processedDigits > 8) overflow = true;
            result = tmp;
            return true;
        }

        private static string EatAllWhitespace(string str)
        {
            // Find the first whitespace character. If there is none, just return the input.
            int i;
            for (i = 0; i < str.Length && !char.IsWhiteSpace(str[i]); i++) ;
            if (i == str.Length)
            {
                return str;
            }

            // There was at least one whitespace. Copy over everything prior to it to a new array.
            var chArr = new char[str.Length];
            int newLength = 0;
            if (i > 0)
            {
                newLength = i;
                str.CopyTo(0, chArr, 0, i);
            }

            // Loop through the remaining chars, copying over non-whitespace.
            for (; i < str.Length; i++)
            {
                char c = str[i];
                if (!char.IsWhiteSpace(c))
                {
                    chArr[newLength++] = c;
                }
            }

            // Return the string with the whitespace removed.
            return new string(chArr, 0, newLength);
        }

        private static bool IsHexPrefix(string str, int i) =>
            i + 1 < str.Length &&
            str[i] == '0' &&
            (str[i + 1] | 0x20) == 'x';

        public static unsafe Guid NewGuid()
        {
            byte[] bytes = new byte[16];
            fixed (byte* buffer = bytes)
            {
                Interop.GetRandomBytes(buffer, bytes.Length);
            }

            // The version 4 and the RFC 4122 variant bits, as .NET sets them.
            Guid g = new Guid(bytes);
            unchecked
            {
                return new Guid(g._a, g._b, (short)((g._c & ~VersionMask) | Version4Value), (byte)((g._d & ~Variant10xxMask) | Variant10xxValue),
                                g._e, g._f, g._g, g._h, g._i, g._j, g._k);
            }
        }

        // Returns an unsigned byte array containing the GUID: a, b and c little-endian, then the bytes d to k, the same
        // layout on every byte order.
        public byte[] ToByteArray()
        {
            var g = new byte[16];
            g[0] = (byte)_a;
            g[1] = (byte)(_a >> 8);
            g[2] = (byte)(_a >> 16);
            g[3] = (byte)(_a >> 24);
            g[4] = (byte)_b;
            g[5] = (byte)(_b >> 8);
            g[6] = (byte)_c;
            g[7] = (byte)(_c >> 8);
            g[8] = _d;
            g[9] = _e;
            g[10] = _f;
            g[11] = _g;
            g[12] = _h;
            g[13] = _i;
            g[14] = _j;
            g[15] = _k;
            return g;
        }

        // Simply XOR all the bits of the GUID 32 bits at a time, as the fields lie in memory (so the result depends on
        // the byte order, as in .NET).
        public override unsafe int GetHashCode()
        {
            Guid copy = this;
            int* r = (int*)&copy;
            return r[0] ^ r[1] ^ r[2] ^ r[3];
        }

        // Returns true if and only if the guid represented
        //  by o is the same as this instance.
        public override bool Equals(object o) => o is Guid g && EqualsCore(this, g);

        public bool Equals(Guid g) => EqualsCore(this, g);

        private static bool EqualsCore(in Guid left, in Guid right)
        {
            return left._a == right._a && left._b == right._b && left._c == right._c && left._d == right._d && left._e == right._e &&
                   left._f == right._f && left._g == right._g && left._h == right._h && left._i == right._i && left._j == right._j &&
                   left._k == right._k;
        }

        private static int GetResult(uint me, uint them) => me < them ? -1 : 1;

        public int CompareTo(object value)
        {
            if (value == null)
            {
                return 1;
            }
            if (value is not Guid other)
            {
                throw new ArgumentException(SR.Arg_MustBeGuid, nameof(value));
            }
            return CompareTo(other);
        }

        public int CompareTo(Guid value)
        {
            if (value._a != _a)
            {
                return GetResult((uint)_a, (uint)value._a);
            }

            if (value._b != _b)
            {
                return GetResult((uint)_b, (uint)value._b);
            }

            if (value._c != _c)
            {
                return GetResult((uint)_c, (uint)value._c);
            }

            if (value._d != _d)
            {
                return GetResult(_d, value._d);
            }

            if (value._e != _e)
            {
                return GetResult(_e, value._e);
            }

            if (value._f != _f)
            {
                return GetResult(_f, value._f);
            }

            if (value._g != _g)
            {
                return GetResult(_g, value._g);
            }

            if (value._h != _h)
            {
                return GetResult(_h, value._h);
            }

            if (value._i != _i)
            {
                return GetResult(_i, value._i);
            }

            if (value._j != _j)
            {
                return GetResult(_j, value._j);
            }

            if (value._k != _k)
            {
                return GetResult(_k, value._k);
            }

            return 0;
        }

        public static bool operator ==(Guid a, Guid b) => EqualsCore(a, b);

        public static bool operator !=(Guid a, Guid b) => !EqualsCore(a, b);

        // Returns the guid in "registry" format.
        public override string ToString() => ToString("d", null);

        public string ToString(string format)
        {
            return ToString(format, null);
        }

        // IFormattable interface
        // We currently ignore provider
        public string ToString(string format, IFormatProvider provider)
        {
            char open = '\0';
            char close = '\0';
            bool dashes = true;
            if (!string.IsNullOrEmpty(format))
            {
                // all acceptable format strings are of length 1
                if (format.Length != 1)
                {
                    ThrowBadGuidFormatSpecification();
                }

                switch (format[0] | 0x20)
                {
                    case 'd':
                        break;

                    case 'n':
                        dashes = false;
                        break;

                    case 'b':
                        open = '{';
                        close = '}';
                        break;

                    case 'p':
                        open = '(';
                        close = ')';
                        break;

                    case 'x':
                        return FormatX();

                    default:
                        ThrowBadGuidFormatSpecification();
                        break;
                };
            }

            // [{|(]dddddddd[-]dddd[-]dddd[-]dddd[-]dddddddddddd[}|)]
            char[] chars = new char[(dashes ? 36 : 32) + (open != '\0' ? 2 : 0)];
            int p = 0;
            if (open != '\0')
            {
                chars[p++] = open;
            }
            p = HexsToChars(chars, p, _a >> 24, _a >> 16);
            p = HexsToChars(chars, p, _a >> 8, _a);
            if (dashes)
            {
                chars[p++] = '-';
            }
            p = HexsToChars(chars, p, _b >> 8, _b);
            if (dashes)
            {
                chars[p++] = '-';
            }
            p = HexsToChars(chars, p, _c >> 8, _c);
            if (dashes)
            {
                chars[p++] = '-';
            }
            p = HexsToChars(chars, p, _d, _e);
            if (dashes)
            {
                chars[p++] = '-';
            }
            p = HexsToChars(chars, p, _f, _g);
            p = HexsToChars(chars, p, _h, _i);
            p = HexsToChars(chars, p, _j, _k);
            if (close != '\0')
            {
                chars[p] = close;
            }
            return new string(chars);
        }

        private static char ToCharLower(int value)
        {
            value &= 0xF;
            return (char)(value < 10 ? '0' + value : 'a' + value - 10);
        }

        private static int HexsToChars(char[] guidChars, int p, int a, int b)
        {
            guidChars[p] = ToCharLower(a >> 4);
            guidChars[p + 1] = ToCharLower(a);

            guidChars[p + 2] = ToCharLower(b >> 4);
            guidChars[p + 3] = ToCharLower(b);

            return p + 4;
        }

        // {0xdddddddd,0xdddd,0xdddd,{0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd,0xdd}}
        private string FormatX()
        {
            char[] dest = new char[68];
            dest[0] = '{';
            dest[1] = '0';
            dest[2] = 'x';
            for (int i = 0; i < 8; i++)
            {
                dest[3 + i] = ToCharLower(_a >> (28 - 4 * i));
            }
            dest[11] = ',';
            dest[12] = '0';
            dest[13] = 'x';
            for (int i = 0; i < 4; i++)
            {
                dest[14 + i] = ToCharLower(_b >> (12 - 4 * i));
            }
            dest[18] = ',';
            dest[19] = '0';
            dest[20] = 'x';
            for (int i = 0; i < 4; i++)
            {
                dest[21 + i] = ToCharLower(_c >> (12 - 4 * i));
            }
            dest[25] = ',';
            dest[26] = '{';
            WriteHex(dest, 27, _d);
            WriteHex(dest, 32, _e);
            WriteHex(dest, 37, _f);
            WriteHex(dest, 42, _g);
            WriteHex(dest, 47, _h);
            WriteHex(dest, 52, _i);
            WriteHex(dest, 57, _j);
            WriteHex(dest, 62, _k, appendComma: false);
            dest[66] = '}';
            dest[67] = '}';
            return new string(dest);

            static void WriteHex(char[] dest, int offset, int val, bool appendComma = true)
            {
                dest[offset + 0] = '0';
                dest[offset + 1] = 'x';
                dest[offset + 2] = ToCharLower(val >> 4);
                dest[offset + 3] = ToCharLower(val);
                if (appendComma)
                {
                    dest[offset + 4] = ',';
                }
            }
        }

        public static bool operator <(Guid left, Guid right) => left.CompareTo(right) < 0;

        public static bool operator <=(Guid left, Guid right) => left.CompareTo(right) <= 0;

        public static bool operator >(Guid left, Guid right) => left.CompareTo(right) > 0;

        public static bool operator >=(Guid left, Guid right) => left.CompareTo(right) >= 0;

        private static void ThrowBadGuidFormatSpecification() =>
            throw new FormatException(SR.Format_InvalidGuidFormatSpecification);
    }
}

// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/Common/src/System/Reflection/AssemblyNameParser.cs
// (adapted for IronNet: a class over a string with a StringBuilder in place of the ref struct over a span).

using System.Globalization;
using System.IO;
using System.Text;

namespace System.Reflection
{
    // Parses an assembly display name (II.6.2.1 identities, in .NET's display-name syntax).
    internal sealed class AssemblyNameParser
    {
        internal readonly struct AssemblyNameParts
        {
            public AssemblyNameParts(string name, Version version, string cultureName, AssemblyNameFlags flags, byte[] publicKeyOrToken)
            {
                _name = name;
                _version = version;
                _cultureName = cultureName;
                _flags = flags;
                _publicKeyOrToken = publicKeyOrToken;
            }

            public readonly string _name;
            public readonly Version _version;
            public readonly string _cultureName;
            public readonly AssemblyNameFlags _flags;
            public readonly byte[] _publicKeyOrToken;
        }

        private enum Token
        {
            Equals = 1,
            Comma = 2,
            String = 3,
            End = 4,
        }

        [Flags]
        private enum AttributeKind
        {
            Version = 1,
            Culture = 2,
            PublicKeyOrToken = 4,
            ProcessorArchitecture = 8,
            Retargetable = 16,
            ContentType = 32
        }

        private readonly string _input;
        private int _index;

        private AssemblyNameParser(string input)
        {
            if (input.Length == 0)
            {
                throw new ArgumentException(SR.Format_StringZeroLength);
            }

            _input = input;
            _index = 0;
        }

        public static AssemblyNameParts Parse(string name)
        {
            AssemblyNameParser parser = new AssemblyNameParser(name);
            AssemblyNameParts result = default;
            if (parser.TryParse(ref result))
            {
                return result;
            }
            throw new FileLoadException(SR.InvalidAssemblyName, name);
        }

        private static bool TryRecordNewSeen(ref AttributeKind seenAttributes, AttributeKind newAttribute)
        {
            if ((seenAttributes & newAttribute) != 0)
            {
                return false;
            }
            seenAttributes |= newAttribute;
            return true;
        }

        private bool TryParse(ref AssemblyNameParts result)
        {
            // Name must come first.
            if (!TryGetNextToken(out string name, out Token token) || token != Token.String || string.IsNullOrEmpty(name))
            {
                return false;
            }

            Version version = null;
            string cultureName = null;
            byte[] pkt = null;
            AssemblyNameFlags flags = 0;

            AttributeKind alreadySeen = default;
            if (!TryGetNextToken(out _, out token))
            {
                return false;
            }

            while (token != Token.End)
            {
                if (token != Token.Comma)
                {
                    return false;
                }

                if (!TryGetNextToken(out string attributeName, out token) || token != Token.String)
                {
                    return false;
                }

                if (!TryGetNextToken(out _, out token) || token != Token.Equals)
                {
                    return false;
                }

                if (!TryGetNextToken(out string attributeValue, out token) || token != Token.String)
                {
                    return false;
                }

                if (attributeName == string.Empty)
                {
                    return false;
                }

                if (IsAttribute(attributeName, "Version"))
                {
                    if (!TryRecordNewSeen(ref alreadySeen, AttributeKind.Version) || !TryParseVersion(attributeValue, ref version))
                    {
                        return false;
                    }
                }
                else if (IsAttribute(attributeName, "Culture"))
                {
                    if (!TryRecordNewSeen(ref alreadySeen, AttributeKind.Culture))
                    {
                        return false;
                    }
                    cultureName = attributeValue.Equals("Neutral", StringComparison.OrdinalIgnoreCase) ? "" : attributeValue;
                }
                else if (IsAttribute(attributeName, "PublicKeyToken"))
                {
                    if (!TryRecordNewSeen(ref alreadySeen, AttributeKind.PublicKeyOrToken) || !TryParsePKT(attributeValue, isToken: true, out pkt))
                    {
                        return false;
                    }
                }
                else if (IsAttribute(attributeName, "PublicKey"))
                {
                    if (!TryRecordNewSeen(ref alreadySeen, AttributeKind.PublicKeyOrToken) || !TryParsePKT(attributeValue, isToken: false, out pkt))
                    {
                        return false;
                    }
                    flags |= AssemblyNameFlags.PublicKey;
                }
                else if (IsAttribute(attributeName, "ProcessorArchitecture"))
                {
                    if (!TryRecordNewSeen(ref alreadySeen, AttributeKind.ProcessorArchitecture) || !TryParseProcessorArchitecture(attributeValue, out ProcessorArchitecture arch))
                    {
                        return false;
                    }
                    flags |= (AssemblyNameFlags)(((int)arch) << 4);
                }
                else if (IsAttribute(attributeName, "Retargetable"))
                {
                    if (!TryRecordNewSeen(ref alreadySeen, AttributeKind.Retargetable))
                    {
                        return false;
                    }

                    if (attributeValue.Equals("Yes", StringComparison.OrdinalIgnoreCase))
                    {
                        flags |= AssemblyNameFlags.Retargetable;
                    }
                    else if (!attributeValue.Equals("No", StringComparison.OrdinalIgnoreCase))
                    {
                        return false;
                    }
                }
                else if (IsAttribute(attributeName, "ContentType"))
                {
                    if (!TryRecordNewSeen(ref alreadySeen, AttributeKind.ContentType) || !attributeValue.Equals("WindowsRuntime", StringComparison.OrdinalIgnoreCase))
                    {
                        return false;
                    }
                    flags |= (AssemblyNameFlags)(((int)AssemblyContentType.WindowsRuntime) << 9);
                }
                // An unknown attribute is ignored, for compatibility with .NET Framework.

                if (!TryGetNextToken(out _, out token))
                {
                    return false;
                }
            }

            result = new AssemblyNameParts(name, version, cultureName, flags, pkt);
            return true;
        }

        private static bool IsAttribute(string candidate, string attributeKind)
        {
            return candidate.Equals(attributeKind, StringComparison.OrdinalIgnoreCase);
        }

        private static bool TryParseVersion(string attributeValue, ref Version version)
        {
            string[] parts = attributeValue.Split('.');
            if (parts.Length < 2 || parts.Length > 4)
            {
                return false;
            }

            ushort[] versionNumbers = { ushort.MaxValue, ushort.MaxValue, ushort.MaxValue, ushort.MaxValue };
            for (int i = 0; i < parts.Length; i++)
            {
                if (!ushort.TryParse(parts[i], NumberStyles.None, NumberFormatInfo.InvariantInfo, out versionNumbers[i]))
                {
                    return false;
                }
            }

            if (versionNumbers[0] == ushort.MaxValue || versionNumbers[1] == ushort.MaxValue)
            {
                return false;
            }

            version =
                versionNumbers[2] == ushort.MaxValue ? new Version(versionNumbers[0], versionNumbers[1]) :
                versionNumbers[3] == ushort.MaxValue ? new Version(versionNumbers[0], versionNumbers[1], versionNumbers[2]) :
                new Version(versionNumbers[0], versionNumbers[1], versionNumbers[2], versionNumbers[3]);
            return true;
        }

        private static bool TryParsePKT(string attributeValue, bool isToken, out byte[] result)
        {
            if (attributeValue.Equals("null", StringComparison.OrdinalIgnoreCase) || attributeValue == string.Empty)
            {
                result = Array.Empty<byte>();
                return true;
            }

            if (attributeValue.Length % 2 != 0 || (isToken && attributeValue.Length != 8 * 2))
            {
                result = null;
                return false;
            }

            byte[] pkt = new byte[attributeValue.Length / 2];
            for (int i = 0; i < pkt.Length; i++)
            {
                int high = HexDigitValue(attributeValue[2 * i]);
                int low = HexDigitValue(attributeValue[2 * i + 1]);
                if (high < 0 || low < 0)
                {
                    result = null;
                    return false;
                }
                pkt[i] = (byte)((high << 4) | low);
            }

            result = pkt;
            return true;
        }

        private static int HexDigitValue(char c)
        {
            if (c >= '0' && c <= '9')
            {
                return c - '0';
            }
            if (c >= 'a' && c <= 'f')
            {
                return c - 'a' + 10;
            }
            if (c >= 'A' && c <= 'F')
            {
                return c - 'A' + 10;
            }
            return -1;
        }

        private static bool TryParseProcessorArchitecture(string attributeValue, out ProcessorArchitecture result)
        {
            if (attributeValue.Equals("msil", StringComparison.OrdinalIgnoreCase))
            {
                result = ProcessorArchitecture.MSIL;
            }
            else if (attributeValue.Equals("x86", StringComparison.OrdinalIgnoreCase))
            {
                result = ProcessorArchitecture.X86;
            }
            else if (attributeValue.Equals("ia64", StringComparison.OrdinalIgnoreCase))
            {
                result = ProcessorArchitecture.IA64;
            }
            else if (attributeValue.Equals("amd64", StringComparison.OrdinalIgnoreCase))
            {
                result = ProcessorArchitecture.Amd64;
            }
            else if (attributeValue.Equals("arm", StringComparison.OrdinalIgnoreCase))
            {
                result = ProcessorArchitecture.Arm;
            }
            else
            {
                result = ProcessorArchitecture.None;
            }
            return result != ProcessorArchitecture.None;
        }

        private static bool IsWhiteSpace(char ch)
        {
            return ch == '\n' || ch == '\r' || ch == ' ' || ch == '\t';
        }

        // The next character, '\0' at the end of the input; false for an embedded NUL.
        private bool TryGetNextChar(out char ch)
        {
            if (_index < _input.Length)
            {
                ch = _input[_index++];
                if (ch == '\0')
                {
                    return false;
                }
            }
            else
            {
                ch = '\0';
            }

            return true;
        }

        // The next token; for Token.String, tokenString is its text with escapes and quotes removed.
        private bool TryGetNextToken(out string tokenString, out Token token)
        {
            tokenString = string.Empty;
            char c;

            while (true)
            {
                if (!TryGetNextChar(out c))
                {
                    token = default;
                    return false;
                }

                switch (c)
                {
                    case ',':
                        token = Token.Comma;
                        return true;
                    case '=':
                        token = Token.Equals;
                        return true;
                    case '\0':
                        token = Token.End;
                        return true;
                }

                if (!IsWhiteSpace(c))
                {
                    break;
                }
            }

            StringBuilder sb = new StringBuilder();

            char quoteChar = '\0';
            if (c == '\'' || c == '"')
            {
                quoteChar = c;
                if (!TryGetNextChar(out c))
                {
                    token = default;
                    return false;
                }
            }

            for (; ; )
            {
                if (c == 0)
                {
                    if (quoteChar != 0)
                    {
                        // The end of the input inside quotes is an error.
                        token = default;
                        return false;
                    }
                    break;
                }

                if (quoteChar != 0 && c == quoteChar)
                {
                    break;
                }

                if (quoteChar == 0 && (c == ',' || c == '='))
                {
                    _index--;
                    break;
                }

                if (quoteChar == 0 && (c == '\'' || c == '"'))
                {
                    token = default;
                    return false;
                }

                if (c == '\\')
                {
                    if (!TryGetNextChar(out c))
                    {
                        token = default;
                        return false;
                    }

                    switch (c)
                    {
                        case '\\':
                        case ',':
                        case '=':
                        case '\'':
                        case '"':
                            sb.Append(c);
                            break;
                        case 't':
                            sb.Append('\t');
                            break;
                        case 'r':
                            sb.Append('\r');
                            break;
                        case 'n':
                            sb.Append('\n');
                            break;
                        default:
                            token = default;
                            return false;
                    }
                }
                else
                {
                    sb.Append(c);
                }

                if (!TryGetNextChar(out c))
                {
                    token = default;
                    return false;
                }
            }

            int length = sb.Length;
            if (quoteChar == 0)
            {
                while (length > 0 && IsWhiteSpace(sb[length - 1]))
                {
                    length--;
                }
            }

            tokenString = sb.ToString(0, length);
            token = Token.String;
            return true;
        }
    }
}

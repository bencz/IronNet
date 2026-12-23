// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/Common/src/System/Reflection/AssemblyNameFormatter.cs
// (adapted for IronNet: a StringBuilder in place of the ValueStringBuilder).

using System.Text;

namespace System.Reflection
{
    // Writes an assembly display name, the inverse of AssemblyNameParser.
    internal static class AssemblyNameFormatter
    {
        private const int PublicKeyTokenLength = 8;

        public static string ComputeDisplayName(string name, Version version, string cultureName, byte[] pkt, AssemblyNameFlags flags = 0, AssemblyContentType contentType = 0, byte[] pk = null)
        {
            StringBuilder sb = new StringBuilder();
            AppendQuoted(sb, name);

            if (version != null)
            {
                ushort major = (ushort)version.Major;
                if (major != ushort.MaxValue)
                {
                    sb.Append(", Version=").Append(major);

                    ushort minor = (ushort)version.Minor;
                    if (minor != ushort.MaxValue)
                    {
                        sb.Append('.').Append(minor);

                        ushort build = (ushort)version.Build;
                        if (build != ushort.MaxValue)
                        {
                            sb.Append('.').Append(build);

                            ushort revision = (ushort)version.Revision;
                            if (revision != ushort.MaxValue)
                            {
                                sb.Append('.').Append(revision);
                            }
                        }
                    }
                }
            }

            if (cultureName != null)
            {
                if (cultureName.Length == 0)
                {
                    cultureName = "neutral";
                }
                sb.Append(", Culture=");
                AppendQuoted(sb, cultureName);
            }

            byte[] keyOrToken = pkt ?? pk;
            if (keyOrToken != null)
            {
                if (pkt != null)
                {
                    if (pkt.Length > PublicKeyTokenLength)
                    {
                        throw new ArgumentException();
                    }

                    sb.Append(", PublicKeyToken=");
                }
                else
                {
                    sb.Append(", PublicKey=");
                }

                if (keyOrToken.Length == 0)
                {
                    sb.Append("null");
                }
                else
                {
                    for (int i = 0; i < keyOrToken.Length; i++)
                    {
                        sb.Append("0123456789abcdef"[keyOrToken[i] >> 4]).Append("0123456789abcdef"[keyOrToken[i] & 0xF]);
                    }
                }
            }

            if ((flags & AssemblyNameFlags.Retargetable) != 0)
            {
                sb.Append(", Retargetable=Yes");
            }

            if (contentType == AssemblyContentType.WindowsRuntime)
            {
                sb.Append(", ContentType=WindowsRuntime");
            }

            return sb.ToString();
        }

        // s with the characters the parser treats specially escaped, quoted when it has surrounding white space or a
        // quote character.
        private static void AppendQuoted(StringBuilder sb, string s)
        {
            const char quoteChar = '"';
            bool needsQuoting = s.Length != s.Trim().Length || s.IndexOf('"') >= 0 || s.IndexOf('\'') >= 0;

            if (needsQuoting)
            {
                sb.Append(quoteChar);
            }

            for (int i = 0; i < s.Length; i++)
            {
                switch (s[i])
                {
                    case '\\':
                    case ',':
                    case '=':
                    case '\'':
                    case '"':
                        sb.Append('\\');
                        break;
                    case '\t':
                        sb.Append("\\t");
                        continue;
                    case '\r':
                        sb.Append("\\r");
                        continue;
                    case '\n':
                        sb.Append("\\n");
                        continue;
                }

                sb.Append(s[i]);
            }

            if (needsQuoting)
            {
                sb.Append(quoteChar);
            }
        }
    }
}

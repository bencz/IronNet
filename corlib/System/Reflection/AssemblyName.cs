// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Reflection/AssemblyName.cs
// (adapted for IronNet: no serialization, KeyPair or GetAssemblyName(file); EscapeCodeBase over a StringBuilder).

using System.Configuration.Assemblies;
using System.Text;
using CultureInfo = System.Globalization.CultureInfo;

namespace System.Reflection
{
    public sealed class AssemblyName : ICloneable
    {
        private string _name;
        private byte[] _publicKey;
        private byte[] _publicKeyToken;
        private CultureInfo _cultureInfo;
        private string _codeBase;
        private Version _version;

        private AssemblyHashAlgorithm _hashAlgorithm;

        private AssemblyVersionCompatibility _versionCompatibility;
        private AssemblyNameFlags _flags;

        public AssemblyName(string assemblyName)
            : this()
        {
            ArgumentException.ThrowIfNullOrEmpty(assemblyName);
            if (assemblyName[0] == '\0')
            {
                throw new ArgumentException(SR.Format_StringZeroLength);
            }

            AssemblyNameParser.AssemblyNameParts parts = AssemblyNameParser.Parse(assemblyName);
            _name = parts._name;
            _version = parts._version;
            _flags = parts._flags;
            if ((parts._flags & AssemblyNameFlags.PublicKey) != 0)
            {
                _publicKey = parts._publicKeyOrToken;
            }
            else
            {
                _publicKeyToken = parts._publicKeyOrToken;
            }

            if (parts._cultureName != null)
            {
                _cultureInfo = new CultureInfo(parts._cultureName);
            }
        }

        public AssemblyName()
        {
            _versionCompatibility = AssemblyVersionCompatibility.SameMachine;
        }

        public string Name
        {
            get => _name;
            set => _name = value;
        }

        public Version Version
        {
            get => _version;
            set => _version = value;
        }

        public CultureInfo CultureInfo
        {
            get => _cultureInfo;
            set => _cultureInfo = value;
        }

        public string CultureName
        {
            get => _cultureInfo?.Name;
            set => _cultureInfo = (value == null) ? null : new CultureInfo(value);
        }

        public string CodeBase
        {
            get => _codeBase;
            set => _codeBase = value;
        }

        public string EscapedCodeBase => _codeBase == null ? null : EscapeCodeBase(_codeBase);

        public ProcessorArchitecture ProcessorArchitecture
        {
            get
            {
                int x = (((int)_flags) & 0x70) >> 4;
                if (x > 5)
                {
                    x = 0;
                }
                return (ProcessorArchitecture)x;
            }
            set
            {
                int x = ((int)value) & 0x07;
                if (x <= 5)
                {
                    _flags = (AssemblyNameFlags)((int)_flags & unchecked((int)0xFFFFFF0F));
                    _flags |= (AssemblyNameFlags)(x << 4);
                }
            }
        }

        public AssemblyContentType ContentType
        {
            get
            {
                int x = (((int)_flags) & 0x00000E00) >> 9;
                if (x > 1)
                {
                    x = 0;
                }
                return (AssemblyContentType)x;
            }
            set
            {
                int x = ((int)value) & 0x07;
                if (x <= 1)
                {
                    _flags = (AssemblyNameFlags)((int)_flags & unchecked((int)0xFFFFF1FF));
                    _flags |= (AssemblyNameFlags)(x << 9);
                }
            }
        }

        public object Clone()
        {
            return new AssemblyName
            {
                _name = _name,
                _publicKey = (byte[])_publicKey?.Clone(),
                _publicKeyToken = (byte[])_publicKeyToken?.Clone(),
                _cultureInfo = _cultureInfo,
                _version = _version,
                _flags = _flags,
                _codeBase = _codeBase,
                _hashAlgorithm = _hashAlgorithm,
                _versionCompatibility = _versionCompatibility,
            };
        }

        public byte[] GetPublicKey()
        {
            return _publicKey;
        }

        public void SetPublicKey(byte[] publicKey)
        {
            _publicKey = publicKey;

            if (publicKey == null)
            {
                _flags &= ~AssemblyNameFlags.PublicKey;
            }
            else
            {
                _flags |= AssemblyNameFlags.PublicKey;
            }
        }

        // The token, computed from the public key on first use when only the key is known.
        public byte[] GetPublicKeyToken() => _publicKeyToken ??= AssemblyNameHelpers.ComputePublicKeyToken(_publicKey);

        public void SetPublicKeyToken(byte[] publicKeyToken)
        {
            _publicKeyToken = publicKeyToken;
        }

        // The PublicKey and Retargetable flags; the processor architecture and the content type have their own
        // properties.
        public AssemblyNameFlags Flags
        {
            get => (AssemblyNameFlags)((uint)_flags & 0xFFFFF10F);
            set
            {
                _flags &= unchecked((AssemblyNameFlags)0x00000EF0);
                _flags |= value & unchecked((AssemblyNameFlags)0xFFFFF10F);
            }
        }

        internal AssemblyNameFlags RawFlags
        {
            set => _flags = value;
        }

        public AssemblyHashAlgorithm HashAlgorithm
        {
            get => _hashAlgorithm;
            set => _hashAlgorithm = value;
        }

        public AssemblyVersionCompatibility VersionCompatibility
        {
            get => _versionCompatibility;
            set => _versionCompatibility = value;
        }

        public string FullName
        {
            get
            {
                if (string.IsNullOrEmpty(Name))
                {
                    return string.Empty;
                }

                // GetPublicKeyToken would keep the computed token in this name, which FullName must not do.
                byte[] pkt = _publicKeyToken ?? AssemblyNameHelpers.ComputePublicKeyToken(_publicKey);
                return AssemblyNameFormatter.ComputeDisplayName(Name, Version, CultureName, pkt, Flags, ContentType);
            }
        }

        public override string ToString()
        {
            string s = FullName;
            return s ?? base.ToString();
        }

        public static bool ReferenceMatchesDefinition(AssemblyName reference, AssemblyName definition)
        {
            if (ReferenceEquals(reference, definition))
            {
                return true;
            }
            ArgumentNullException.ThrowIfNull(reference);
            ArgumentNullException.ThrowIfNull(definition);

            string refName = reference.Name ?? string.Empty;
            string defName = definition.Name ?? string.Empty;
            return refName.Equals(defName, StringComparison.OrdinalIgnoreCase);
        }

        // codebase with every character outside the URI unreserved and reserved sets percent-encoded as UTF-8 (the
        // escaping of System.Private.Uri's UriHelper).
        internal static string EscapeCodeBase(string codebase)
        {
            if (codebase == null)
            {
                return string.Empty;
            }

            StringBuilder sb = new StringBuilder(codebase.Length);
            byte[] utf8 = new byte[4];
            for (int i = 0; i < codebase.Length; i++)
            {
                char ch = codebase[i];
                if (ch < 0x80)
                {
                    if (UnreservedReserved.IndexOf(ch) >= 0)
                    {
                        sb.Append(ch);
                    }
                    else
                    {
                        PercentEncodeByte((byte)ch, sb);
                    }
                    continue;
                }

                // A non-ASCII scalar, a lone surrogate as U+FFFD, is escaped byte by byte of its UTF-8 form.
                int length = char.IsHighSurrogate(ch) && i + 1 < codebase.Length && char.IsLowSurrogate(codebase[i + 1]) ? 2 : 1;
                string scalar = length == 2 ? codebase.Substring(i, 2) : (char.IsSurrogate(ch) ? "�" : codebase.Substring(i, 1));
                int count = Encoding.UTF8.GetBytes(scalar, 0, scalar.Length, utf8, 0);
                for (int b = 0; b < count; b++)
                {
                    PercentEncodeByte(utf8[b], sb);
                }
                i += length - 1;
            }
            return sb.ToString();
        }

        private static void PercentEncodeByte(byte ch, StringBuilder sb)
        {
            sb.Append('%').Append("0123456789ABCDEF"[ch >> 4]).Append("0123456789ABCDEF"[ch & 0xF]);
        }

        private const string UnreservedReserved = "!#$&'()*+,-./0123456789:;=?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[]_abcdefghijklmnopqrstuvwxyz~";
    }
}

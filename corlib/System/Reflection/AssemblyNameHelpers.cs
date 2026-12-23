// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Reflection/AssemblyNameHelpers.StrongName.cs
// (adapted for IronNet: the SHA-1 of the key is the loader's, iron_public_key_token, through an internal call).

using System.Runtime.CompilerServices;
using System.Security;

namespace System.Reflection
{
    internal static class AssemblyNameHelpers
    {
        public static byte[] ComputePublicKeyToken(byte[] publicKey)
        {
            if (publicKey == null)
            {
                return null;
            }

            if (publicKey.Length == 0)
            {
                return Array.Empty<byte>();
            }

            if (!IsValidPublicKey(publicKey))
            {
                throw new SecurityException(SR.Security_InvalidAssemblyPublicKey);
            }

            byte[] publicKeyToken = new byte[PublicKeyTokenLength];
            ComputePublicKeyTokenCore(publicKey, publicKeyToken);
            return publicKeyToken;
        }

        // The token of a key blob (II.6.2.1.3), written into token.
        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void ComputePublicKeyTokenCore(byte[] publicKey, byte[] token);

        // A port of StrongNameIsValidPublicKey (src/coreclr/md/runtime/strongnameinternal.cpp).
        private static bool IsValidPublicKey(byte[] publicKey)
        {
            uint publicKeyLength = (uint)publicKey.Length;

            // At least the header and 4 bytes, for compatibility with .NET Framework.
            if (publicKeyLength < SizeOfPublicKeyBlob + 4)
            {
                return false;
            }

            uint sigAlgID = ReadUInt32LittleEndian(publicKey, 0);
            uint hashAlgID = ReadUInt32LittleEndian(publicKey, 4);
            uint cbPublicKey = ReadUInt32LittleEndian(publicKey, 8);

            // The header and the key data that it announces, exactly.
            if (cbPublicKey != publicKeyLength - SizeOfPublicKeyBlob)
            {
                return false;
            }

            // The ECMA key does not look like a valid key, so it skips the checks below.
            if (publicKey.Length == EcmaKey.Length)
            {
                bool isEcmaKey = true;
                for (int i = 0; i < EcmaKey.Length; i++)
                {
                    if (publicKey[i] != EcmaKey[i])
                    {
                        isEcmaKey = false;
                        break;
                    }
                }
                if (isEcmaKey)
                {
                    return true;
                }
            }

            bool fHashAlgorithmValid = GetAlgClass(hashAlgID) == ALG_CLASS_HASH && GetAlgSid(hashAlgID) >= ALG_SID_SHA1;
            if (hashAlgID != 0 && !fHashAlgorithmValid)
            {
                return false;
            }

            bool fSignatureAlgorithmValid = GetAlgClass(sigAlgID) == ALG_CLASS_SIGNATURE;
            if (sigAlgID != 0 && !fSignatureAlgorithmValid)
            {
                return false;
            }

            // The key blob must be a PUBLICKEYBLOB.
            return publicKey[SizeOfPublicKeyBlob] == PUBLICKEYBLOB;
        }

        private static uint ReadUInt32LittleEndian(byte[] data, int offset)
        {
            return data[offset] | ((uint)data[offset + 1] << 8) | ((uint)data[offset + 2] << 16) | ((uint)data[offset + 3] << 24);
        }

        // The constants and macros of WinCrypt.h.
        private static uint GetAlgClass(uint x) => x & (7 << 13);

        private static uint GetAlgSid(uint x) => x & 511;

        private const uint ALG_CLASS_HASH = 4 << 13;
        private const uint ALG_SID_SHA1 = 4;
        private const uint ALG_CLASS_SIGNATURE = 1 << 13;
        private const uint PUBLICKEYBLOB = 0x6;

        private const uint SizeOfPublicKeyBlob = 12;

        private const int PublicKeyTokenLength = 8;

        private static readonly byte[] EcmaKey = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    }
}

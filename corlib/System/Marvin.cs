// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Marvin.cs
// (adapted for IronNet: the hash itself runs natively, SpanHelpers.ComputeHash in src/corlib/string.c).

namespace System
{
    internal static class Marvin
    {
        // The per-process random key of string hashing, so that hash codes cannot be predicted to flood a dictionary.
        public static ulong DefaultSeed { get; } = GenerateSeed();

        internal static unsafe ulong GenerateSeed()
        {
            ulong seed;
            Interop.GetRandomBytes((byte*)&seed, sizeof(ulong));
            return seed;
        }
    }
}

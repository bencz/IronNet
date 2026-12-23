// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Collections/Generic/EqualityComparer.cs
// (adapted for IronNet: without the span-based alternate lookup and serialization).

namespace System.Collections.Generic
{
    internal sealed class StringEqualityComparer : EqualityComparer<string>
    {
        public override bool Equals(string x, string y) => string.Equals(x, y);

        public override int GetHashCode(string obj) => obj?.GetHashCode() ?? 0;

        public override bool Equals(object obj) => obj is StringEqualityComparer;

        public override int GetHashCode() => GetType().GetHashCode();
    }
}

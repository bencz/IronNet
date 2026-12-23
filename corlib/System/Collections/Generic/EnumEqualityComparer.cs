// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Collections/Generic/EqualityComparer.cs
// and src/coreclr/System.Private.CoreLib/src/System/Collections/Generic/EqualityComparer.CoreCLR.cs
// (adapted for IronNet: internal, as .NET Standard 2.0 does not expose it; the values compare through Enum.Equals).

namespace System.Collections.Generic
{
    internal sealed class EnumEqualityComparer<T> : EqualityComparer<T> where T : struct, Enum
    {
        public override bool Equals(T x, T y) => ((Enum)(object)x).Equals(y);

        public override int GetHashCode(T obj) =>
            obj.GetHashCode();

        public override bool Equals(object obj) =>
            obj != null && GetType() == obj.GetType();

        public override int GetHashCode() =>
            GetType().GetHashCode();
    }
}

// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Collections/Generic/EqualityComparer.cs
// and src/coreclr/System.Private.CoreLib/src/System/Collections/Generic/EqualityComparer.CoreCLR.cs
// (adapted for IronNet: internal, as .NET Standard 2.0 does not expose it; the values compare and hash as the
// underlying type, as RuntimeHelpers.EnumEquals and Enum.GetHashCode do, through their bits read in place, so they are
// not boxed; T is constrained to unmanaged to allow that read).

namespace System.Collections.Generic
{
    internal sealed class EnumEqualityComparer<T> : EqualityComparer<T> where T : unmanaged, Enum
    {
        private readonly TypeCode _underlyingTypeCode = Enum.GetUnderlyingTypeCode(typeof(T));

        public override bool Equals(T x, T y) => Enum.ToRawValue(x) == Enum.ToRawValue(y);

        public override int GetHashCode(T obj) => Enum.GetRawHashCode(_underlyingTypeCode, Enum.ToRawValue(obj));

        public override bool Equals(object obj) =>
            obj != null && GetType() == obj.GetType();

        public override int GetHashCode() =>
            GetType().GetHashCode();
    }
}

// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Collections/Generic/Comparer.cs
// and src/coreclr/System.Private.CoreLib/src/System/Collections/Generic/Comparer.CoreCLR.cs
// (adapted for IronNet: the values compare as the underlying type, as RuntimeHelpers.EnumCompareTo does, through
// their bits read in place, so they are not boxed; T is constrained to unmanaged to allow that read).

namespace System.Collections.Generic
{
    internal sealed class EnumComparer<T> : Comparer<T> where T : unmanaged, Enum
    {
        private readonly TypeCode _underlyingTypeCode = Enum.GetUnderlyingTypeCode(typeof(T));

        public override int Compare(T x, T y) =>
            Enum.CompareRawValues(_underlyingTypeCode, Enum.ToRawValue(x), Enum.ToRawValue(y));

        public override bool Equals(object obj) =>
            obj != null && GetType() == obj.GetType();

        public override int GetHashCode() =>
            GetType().GetHashCode();
    }
}

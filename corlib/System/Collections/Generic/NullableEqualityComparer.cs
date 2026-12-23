// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Collections/Generic/EqualityComparer.cs
// (adapted for IronNet: internal, as .NET Standard 2.0 does not expose it).

namespace System.Collections.Generic
{
    internal sealed class NullableEqualityComparer<T> : EqualityComparer<T?> where T : struct
    {
        public override bool Equals(T? x, T? y)
        {
            if (x.HasValue)
            {
                if (y.HasValue) return EqualityComparer<T>.Default.Equals(x.GetValueOrDefault(), y.GetValueOrDefault());
                return false;
            }
            if (y.HasValue) return false;
            return true;
        }

        public override int GetHashCode(T? obj) =>
            obj.GetHashCode();

        public override bool Equals(object obj) =>
            obj != null && GetType() == obj.GetType();

        public override int GetHashCode() =>
            GetType().GetHashCode();
    }
}

// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Collections/Generic/Comparer.cs
// (adapted for IronNet: internal, as .NET Standard 2.0 does not expose it).

namespace System.Collections.Generic
{
    internal sealed class NullableComparer<T> : Comparer<T?> where T : struct
    {
        public override int Compare(T? x, T? y)
        {
            if (x.HasValue)
            {
                if (y.HasValue) return Comparer<T>.Default.Compare(x.GetValueOrDefault(), y.GetValueOrDefault());
                return 1;
            }
            if (y.HasValue) return -1;
            return 0;
        }

        public override bool Equals(object obj) =>
            obj != null && GetType() == obj.GetType();

        public override int GetHashCode() =>
            GetType().GetHashCode();
    }
}

// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Collections/Generic/EqualityComparer.cs
// (adapted for IronNet: internal, as .NET Standard 2.0 does not expose it; no null tests for value types).

namespace System.Collections.Generic
{
    internal sealed class GenericEqualityComparer<T> : EqualityComparer<T> where T : IEquatable<T>
    {
        // The null tests below box a value-type T in this interpreter, so they are skipped when T cannot be null.
        private readonly bool _isValueType = typeof(T).IsValueType;

        public override bool Equals(T x, T y)
        {
            if (_isValueType)
            {
                return x.Equals(y);
            }

            if (x != null)
            {
                if (y != null) return x.Equals(y);
                return false;
            }
            if (y != null) return false;
            return true;
        }

        public override int GetHashCode(T obj)
        {
            if (_isValueType)
            {
                return obj.GetHashCode();
            }

            return obj?.GetHashCode() ?? 0;
        }

        public override bool Equals(object obj) =>
            obj != null && GetType() == obj.GetType();

        public override int GetHashCode() =>
            GetType().GetHashCode();
    }
}

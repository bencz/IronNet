// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/StringComparer.cs
// (adapted for IronNet: the culture-aware and ordinal comparers are internal, and no serialization).

namespace System
{
    internal sealed class OrdinalComparer : StringComparer
    {
        internal static readonly OrdinalComparer CaseSensitiveInstance = new OrdinalComparer(false);
        internal static readonly OrdinalComparer IgnoreCaseInstance = new OrdinalComparer(true);

        private readonly bool _ignoreCase;

        private OrdinalComparer(bool ignoreCase)
        {
            _ignoreCase = ignoreCase;
        }

        public override int Compare(string x, string y)
        {
            if (ReferenceEquals(x, y))
            {
                return 0;
            }
            if (x == null)
            {
                return -1;
            }
            if (y == null)
            {
                return 1;
            }

            if (_ignoreCase)
            {
                return Globalization.Ordinal.CompareIgnoreCase(x, 0, x.Length, y, 0, y.Length);
            }

            return string.CompareOrdinal(x, y);
        }

        public override bool Equals(string x, string y)
        {
            if (ReferenceEquals(x, y))
            {
                return true;
            }
            if (x == null || y == null)
            {
                return false;
            }

            if (_ignoreCase)
            {
                return x.Length == y.Length && Globalization.Ordinal.EqualsIgnoreCase(x, 0, y, 0, x.Length);
            }
            return x.Equals(y);
        }

        public override int GetHashCode(string obj)
        {
            ArgumentNullException.ThrowIfNull(obj);
            return _ignoreCase ? Globalization.Ordinal.GetHashCodeIgnoreCase(obj) : obj.GetHashCode();
        }

        public override bool Equals(object obj)
        {
            return obj is OrdinalComparer comparer && _ignoreCase == comparer._ignoreCase;
        }

        public override int GetHashCode()
        {
            int hashCode = nameof(OrdinalComparer).GetHashCode();
            return _ignoreCase ? (~hashCode) : hashCode;
        }
    }
}

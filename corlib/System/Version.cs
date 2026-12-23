// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Version.cs
// (adapted for IronNet: strings instead of spans).

using System.Globalization;
using System.Text;

namespace System
{
    // A component that was not specified is stored as -1.
    public sealed class Version : ICloneable, IComparable, IComparable<Version>, IEquatable<Version>
    {
        private readonly int _Major;
        private readonly int _Minor;
        private readonly int _Build;
        private readonly int _Revision;

        public Version(int major, int minor, int build, int revision)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(major);
            ArgumentOutOfRangeException.ThrowIfNegative(minor);
            ArgumentOutOfRangeException.ThrowIfNegative(build);
            ArgumentOutOfRangeException.ThrowIfNegative(revision);

            _Major = major;
            _Minor = minor;
            _Build = build;
            _Revision = revision;
        }

        public Version(int major, int minor, int build)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(major);
            ArgumentOutOfRangeException.ThrowIfNegative(minor);
            ArgumentOutOfRangeException.ThrowIfNegative(build);

            _Major = major;
            _Minor = minor;
            _Build = build;
            _Revision = -1;
        }

        public Version(int major, int minor)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(major);
            ArgumentOutOfRangeException.ThrowIfNegative(minor);

            _Major = major;
            _Minor = minor;
            _Build = -1;
            _Revision = -1;
        }

        public Version(string version)
        {
            Version v = Parse(version);
            _Major = v.Major;
            _Minor = v.Minor;
            _Build = v.Build;
            _Revision = v.Revision;
        }

        public Version()
        {
            _Build = -1;
            _Revision = -1;
        }

        public object Clone()
        {
            return MemberwiseClone();
        }

        public int Major => _Major;

        public int Minor => _Minor;

        public int Build => _Build;

        public int Revision => _Revision;

        public short MajorRevision => (short)(_Revision >> 16);

        public short MinorRevision => (short)(_Revision & 0xFFFF);

        public int CompareTo(object version)
        {
            if (version == null)
            {
                return 1;
            }

            if (version is Version v)
            {
                return CompareTo(v);
            }

            throw new ArgumentException(SR.Arg_MustBeVersion, nameof(version));
        }

        public int CompareTo(Version value)
        {
            return
                ReferenceEquals(value, this) ? 0 :
                value is null ? 1 :
                _Major != value._Major ? (_Major > value._Major ? 1 : -1) :
                _Minor != value._Minor ? (_Minor > value._Minor ? 1 : -1) :
                _Build != value._Build ? (_Build > value._Build ? 1 : -1) :
                _Revision != value._Revision ? (_Revision > value._Revision ? 1 : -1) :
                0;
        }

        public override bool Equals(object obj)
        {
            return Equals(obj as Version);
        }

        public bool Equals(Version obj)
        {
            return ReferenceEquals(obj, this) ||
                (obj is not null &&
                _Major == obj._Major &&
                _Minor == obj._Minor &&
                _Build == obj._Build &&
                _Revision == obj._Revision);
        }

        public override int GetHashCode()
        {
            int accumulator = 0;

            accumulator |= (_Major & 0x0000000F) << 28;
            accumulator |= (_Minor & 0x000000FF) << 20;
            accumulator |= (_Build & 0x000000FF) << 12;
            accumulator |= (_Revision & 0x00000FFF);

            return accumulator;
        }

        public override string ToString()
        {
            return ToString(DefaultFormatFieldCount);
        }

        public string ToString(int fieldCount)
        {
            if ((uint)fieldCount > 4)
            {
                throw new ArgumentException(SR.Format(SR.ArgumentOutOfRange_Bounds_Lower_Upper, "0", "4"), nameof(fieldCount));
            }
            if (fieldCount >= 3 && _Build == -1)
            {
                throw new ArgumentException(SR.Format(SR.ArgumentOutOfRange_Bounds_Lower_Upper, "0", "2"), nameof(fieldCount));
            }
            if (fieldCount == 4 && _Revision == -1)
            {
                throw new ArgumentException(SR.Format(SR.ArgumentOutOfRange_Bounds_Lower_Upper, "0", "3"), nameof(fieldCount));
            }

            StringBuilder text = new StringBuilder();
            for (int i = 0; i < fieldCount; i++)
            {
                if (i != 0)
                {
                    text.Append('.');
                }

                int value = i == 0 ? _Major : i == 1 ? _Minor : i == 2 ? _Build : _Revision;
                text.Append(((uint)value).ToString(CultureInfo.InvariantCulture));
            }
            return text.ToString();
        }

        private int DefaultFormatFieldCount => _Build == -1 ? 2 : _Revision == -1 ? 3 : 4;

        public static Version Parse(string input)
        {
            ArgumentNullException.ThrowIfNull(input);
            return ParseVersion(input, true);
        }

        public static bool TryParse(string input, out Version result)
        {
            if (input == null)
            {
                result = null;
                return false;
            }

            return (result = ParseVersion(input, false)) != null;
        }

        private static Version ParseVersion(string input, bool throwOnFailure)
        {
            int majorEnd = input.IndexOf('.');
            if (majorEnd < 0)
            {
                if (throwOnFailure)
                {
                    throw new ArgumentException(SR.Arg_VersionString, nameof(input));
                }
                return null;
            }

            int buildEnd = -1;
            int minorEnd = input.IndexOf('.', majorEnd + 1);
            if (minorEnd >= 0)
            {
                buildEnd = input.IndexOf('.', minorEnd + 1);
                if (buildEnd >= 0 && input.IndexOf('.', buildEnd + 1) >= 0)
                {
                    if (throwOnFailure)
                    {
                        throw new ArgumentException(SR.Arg_VersionString, nameof(input));
                    }
                    return null;
                }
            }

            int minor, build, revision;

            if (!TryParseComponent(input.Substring(0, majorEnd), nameof(input), throwOnFailure, out int major))
            {
                return null;
            }

            if (minorEnd != -1)
            {
                if (!TryParseComponent(input.Substring(majorEnd + 1, minorEnd - majorEnd - 1), nameof(input), throwOnFailure, out minor))
                {
                    return null;
                }

                if (buildEnd != -1)
                {
                    return TryParseComponent(input.Substring(minorEnd + 1, buildEnd - minorEnd - 1), nameof(build), throwOnFailure, out build) &&
                           TryParseComponent(input.Substring(buildEnd + 1), nameof(revision), throwOnFailure, out revision) ?
                        new Version(major, minor, build, revision) :
                        null;
                }

                return TryParseComponent(input.Substring(minorEnd + 1), nameof(build), throwOnFailure, out build) ? new Version(major, minor, build) : null;
            }

            return TryParseComponent(input.Substring(majorEnd + 1), nameof(input), throwOnFailure, out minor) ? new Version(major, minor) : null;
        }

        private static bool TryParseComponent(string component, string componentName, bool throwOnFailure, out int parsedComponent)
        {
            if (throwOnFailure)
            {
                parsedComponent = int.Parse(component, NumberStyles.Integer, NumberFormatInfo.InvariantInfo);
                ArgumentOutOfRangeException.ThrowIfNegative(parsedComponent, componentName);
                return true;
            }

            return int.TryParse(component, NumberStyles.Integer, NumberFormatInfo.InvariantInfo, out parsedComponent) && parsedComponent >= 0;
        }

        public static bool operator ==(Version v1, Version v2)
        {
            if (v2 is null)
            {
                return v1 is null;
            }

            return ReferenceEquals(v2, v1) || v2.Equals(v1);
        }

        public static bool operator !=(Version v1, Version v2)
        {
            return !(v1 == v2);
        }

        public static bool operator <(Version v1, Version v2)
        {
            if (v1 is null)
            {
                return v2 is not null;
            }

            return v1.CompareTo(v2) < 0;
        }

        public static bool operator <=(Version v1, Version v2)
        {
            if (v1 is null)
            {
                return true;
            }

            return v1.CompareTo(v2) <= 0;
        }

        public static bool operator >(Version v1, Version v2)
        {
            return v2 < v1;
        }

        public static bool operator >=(Version v1, Version v2)
        {
            return v2 <= v1;
        }
    }
}

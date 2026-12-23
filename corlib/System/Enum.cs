// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Enum.cs,
// Enum.EnumInfo.cs and the enum members of RuntimeType.cs
// (adapted for IronNet: the values are kept as ulong zero-extended from the underlying type, which sorts and compares
// them as .NET's unsigned TStorage does, instead of one generic EnumInfo per storage type; the spans, the rare
// underlying types (char, bool, float, double, nint, nuint) and the span-based formatting are left out; the metadata
// reads and the boxing are internal calls in src/corlib/enum.c).

using System.Collections.Generic;
using System.Globalization;
using System.Runtime.CompilerServices;
using System.Text;

namespace System
{
    public abstract class Enum : ValueType, IComparable, IFormattable, IConvertible
    {
        private const char EnumSeparatorChar = ',';

        // The names and values of an enum type in value order, read once per type.
        private sealed class EnumInfo
        {
            public readonly bool HasFlagsAttribute;
            public readonly bool ValuesAreSequentialFromZero;
            public readonly ulong[] Values;
            public readonly string[] Names;
            public readonly TypeCode UnderlyingTypeCode;
            public readonly Type UnderlyingType;

            public EnumInfo(Type enumType)
            {
                UnderlyingType = enumType.GetEnumUnderlyingType();
                UnderlyingTypeCode = GetIntegerTypeCode(UnderlyingType);
                HasFlagsAttribute = HasFlagsAttributeCore(enumType);
                Values = GetEnumRawValues(enumType);
                Names = GetEnumRawNames(enumType);

                if (!AreSorted(Values))
                {
                    Array.Sort(Values, Names);
                }

                ValuesAreSequentialFromZero = AreSequentialFromZero(Values);
            }
        }

        private static readonly Dictionary<Type, EnumInfo> s_enumInfos = new Dictionary<Type, EnumInfo>();

        internal static TypeCode GetUnderlyingTypeCode(Type enumType)
        {
            return GetEnumInfo(enumType).UnderlyingTypeCode;
        }

        // The zero-extended bits of value, read in place so that the generic comparers do not box it (CoreCLR's
        // RuntimeHelpers.EnumCompareTo and EnumEquals reinterpret the value as the underlying type the same way).
        internal static unsafe ulong ToRawValue<TEnum>(TEnum value) where TEnum : unmanaged, Enum
        {
            switch (sizeof(TEnum))
            {
                case 1: return *(byte*)&value;
                case 2: return *(ushort*)&value;
                case 4: return *(uint*)&value;
                default: return *(ulong*)&value;
            }
        }

        private static EnumInfo GetEnumInfo(Type enumType)
        {
            lock (s_enumInfos)
            {
                if (!s_enumInfos.TryGetValue(enumType, out EnumInfo info))
                {
                    info = new EnumInfo(enumType);
                    s_enumInfos.Add(enumType, info);
                }
                return info;
            }
        }

        // The values of the literal fields of enumType in metadata order, zero-extended from the underlying type.
        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern ulong[] GetEnumRawValues(Type enumType);

        // The names of the literal fields of enumType in metadata order.
        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern string[] GetEnumRawNames(Type enumType);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern bool HasFlagsAttributeCore(Type enumType);

        // The value of this boxed enum, zero-extended from its underlying type.
        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern ulong GetRawValue();

        // A boxed value of enumType holding the low bits of value.
        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern object InternalBoxEnum(Type enumType, long value);

        private static TypeCode GetIntegerTypeCode(Type type)
        {
            if (ReferenceEquals(type, typeof(int))) return TypeCode.Int32;
            if (ReferenceEquals(type, typeof(uint))) return TypeCode.UInt32;
            if (ReferenceEquals(type, typeof(long))) return TypeCode.Int64;
            if (ReferenceEquals(type, typeof(ulong))) return TypeCode.UInt64;
            if (ReferenceEquals(type, typeof(short))) return TypeCode.Int16;
            if (ReferenceEquals(type, typeof(ushort))) return TypeCode.UInt16;
            if (ReferenceEquals(type, typeof(sbyte))) return TypeCode.SByte;
            if (ReferenceEquals(type, typeof(byte))) return TypeCode.Byte;
            throw CreateUnknownEnumTypeException();
        }

        private static bool IsIntegerType(Type type) =>
            ReferenceEquals(type, typeof(int)) || ReferenceEquals(type, typeof(uint)) || ReferenceEquals(type, typeof(long)) || ReferenceEquals(type, typeof(ulong)) ||
            ReferenceEquals(type, typeof(short)) || ReferenceEquals(type, typeof(ushort)) || ReferenceEquals(type, typeof(sbyte)) || ReferenceEquals(type, typeof(byte)) ||
            ReferenceEquals(type, typeof(char)) || ReferenceEquals(type, typeof(bool));

        // The mask of the bits of the underlying type in the ulong storage.
        private static ulong StorageMask(TypeCode typeCode) => typeCode switch
        {
            TypeCode.SByte or TypeCode.Byte => 0xFF,
            TypeCode.Int16 or TypeCode.UInt16 => 0xFFFF,
            TypeCode.Int32 or TypeCode.UInt32 => 0xFFFFFFFF,
            _ => ulong.MaxValue,
        };

        // The storage bits as a boxed value of the underlying type.
        private static object StorageToUnderlying(TypeCode typeCode, ulong value) => typeCode switch
        {
            TypeCode.SByte => (sbyte)(byte)value,
            TypeCode.Byte => (byte)value,
            TypeCode.Int16 => (short)(ushort)value,
            TypeCode.UInt16 => (ushort)value,
            TypeCode.Int32 => (int)(uint)value,
            TypeCode.UInt32 => (uint)value,
            TypeCode.Int64 => (long)value,
            _ => value,
        };

        private static string StorageToDecimalString(TypeCode typeCode, ulong value) => typeCode switch
        {
            TypeCode.SByte => ((sbyte)(byte)value).ToString(),
            TypeCode.Byte => ((byte)value).ToString(),
            TypeCode.Int16 => ((short)(ushort)value).ToString(),
            TypeCode.UInt16 => ((ushort)value).ToString(),
            TypeCode.Int32 => ((int)(uint)value).ToString(),
            TypeCode.UInt32 => ((uint)value).ToString(),
            TypeCode.Int64 => ((long)value).ToString(),
            _ => value.ToString(),
        };

        private static Type ValidateRuntimeType(Type enumType)
        {
            ArgumentNullException.ThrowIfNull(enumType);
            if (!enumType.IsEnum)
            {
                throw new ArgumentException(SR.Arg_MustBeEnum, nameof(enumType));
            }
            return enumType;
        }

        public static string GetName(Type enumType, object value)
        {
            ArgumentNullException.ThrowIfNull(enumType);
            return enumType.GetEnumName(value);
        }

        public static string GetName<TEnum>(TEnum value) where TEnum : struct, Enum
        {
            return GetName(typeof(TEnum), ((Enum)(object)value).GetRawValue());
        }

        // Type.GetEnumName of .NET's RuntimeType.
        internal static string GetEnumName(Type enumType, object value)
        {
            ArgumentNullException.ThrowIfNull(value);

            Type valueType = value.GetType();

            if (!(valueType.IsEnum || IsIntegerType(valueType)))
                throw new ArgumentException(SR.Arg_MustBeEnumBaseTypeOrEnum, nameof(value));

            if (!enumType.IsEnum)
                throw new ArgumentException(SR.Arg_MustBeEnum, "enumType");

            // Map the value to a ulong and then look up that value in the enum.
            // This supports numerical values of different types than the enum
            // or its underlying type.
            return GetNameFromUInt64(enumType, ToUInt64(value));
        }

        // For a given underlying type, validate that the specified ulong is in the range
        // of that type.  If it's not, it definitely doesn't match.  If it is, look it up.
        private static string GetNameFromUInt64(Type enumType, ulong uint64Value)
        {
            EnumInfo info = GetEnumInfo(enumType);
            switch (info.UnderlyingTypeCode)
            {
                case TypeCode.SByte:
                    if ((long)uint64Value < sbyte.MinValue || (long)uint64Value > sbyte.MaxValue) return null;
                    return GetName(info, (byte)(sbyte)uint64Value);
                case TypeCode.Byte:
                    if (uint64Value > byte.MaxValue) return null;
                    return GetName(info, uint64Value);
                case TypeCode.Int16:
                    if ((long)uint64Value < short.MinValue || (long)uint64Value > short.MaxValue) return null;
                    return GetName(info, (ushort)(short)uint64Value);
                case TypeCode.UInt16:
                    if (uint64Value > ushort.MaxValue) return null;
                    return GetName(info, uint64Value);
                case TypeCode.Int32:
                    if ((long)uint64Value < int.MinValue || (long)uint64Value > int.MaxValue) return null;
                    return GetName(info, (uint)(int)uint64Value);
                case TypeCode.UInt32:
                    if (uint64Value > uint.MaxValue) return null;
                    return GetName(info, uint64Value);
                default:
                    return GetName(info, uint64Value);
            }
        }

        private static string GetName(Type enumType, ulong value) => GetName(GetEnumInfo(enumType), value);

        // Look up the name for the specified storage value.
        private static string GetName(EnumInfo enumInfo, ulong value)
        {
            string[] names = enumInfo.Names;

            // If the values are known to be sequential starting from 0, then we can simply compare the value
            // against the length of the array.  The value matches iff it's in-bounds, and if it is, the value
            // in the array is where the corresponding name is stored.
            if (enumInfo.ValuesAreSequentialFromZero)
            {
                if (value < (ulong)names.Length)
                {
                    return names[(int)value];
                }
            }
            else
            {
                // Search for the value in the array of values. If we find a non-negative index,
                // that's the location of the corresponding name in the names array.
                int index = FindDefinedIndex(enumInfo.Values, value);
                if ((uint)index < (uint)names.Length)
                {
                    return names[index];
                }
            }

            // Return null so the caller knows no individual named value could be found.
            return null;
        }

        public static string[] GetNames(Type enumType)
        {
            ArgumentNullException.ThrowIfNull(enumType);
            return enumType.GetEnumNames();
        }

        public static string[] GetNames<TEnum>() where TEnum : struct, Enum
        {
            return CopyNames(GetEnumInfo(typeof(TEnum)).Names);
        }

        // Type.GetEnumNames of .NET's RuntimeType: a copy, as callers can modify the array.
        internal static string[] GetEnumNames(Type enumType)
        {
            if (!enumType.IsEnum)
                throw new ArgumentException(SR.Arg_MustBeEnum, "enumType");

            return CopyNames(GetEnumInfo(enumType).Names);
        }

        private static string[] CopyNames(string[] names)
        {
            string[] copy = new string[names.Length];
            Array.Copy(names, copy, names.Length);
            return copy;
        }

        public static Type GetUnderlyingType(Type enumType)
        {
            ArgumentNullException.ThrowIfNull(enumType);
            return enumType.GetEnumUnderlyingType();
        }

        public static TEnum[] GetValues<TEnum>() where TEnum : struct, Enum
        {
            return (TEnum[])GetEnumValues(typeof(TEnum));
        }

        public static Array GetValues(Type enumType)
        {
            ArgumentNullException.ThrowIfNull(enumType);
            return enumType.GetEnumValues();
        }

        // Type.GetEnumValues of .NET's RuntimeType: an array of the enum type, in value order.
        internal static Array GetEnumValues(Type enumType)
        {
            if (!enumType.IsEnum)
                throw new ArgumentException(SR.Arg_MustBeEnum, "enumType");

            ulong[] values = GetEnumInfo(enumType).Values;
            Array result = Array.CreateInstance(enumType, values.Length);
            for (int i = 0; i < values.Length; i++)
            {
                result.SetValue(InternalBoxEnum(enumType, (long)values[i]), i);
            }
            return result;
        }

        public static Array GetValuesAsUnderlyingType<TEnum>() where TEnum : struct, Enum =>
            GetValuesAsUnderlyingType(typeof(TEnum));

        public static Array GetValuesAsUnderlyingType(Type enumType)
        {
            ArgumentNullException.ThrowIfNull(enumType);
            if (!enumType.IsEnum)
                throw new ArgumentException(SR.Arg_MustBeEnum, "enumType");

            EnumInfo info = GetEnumInfo(enumType);
            Array result = Array.CreateInstance(info.UnderlyingType, info.Values.Length);
            for (int i = 0; i < info.Values.Length; i++)
            {
                result.SetValue(StorageToUnderlying(info.UnderlyingTypeCode, info.Values[i]), i);
            }
            return result;
        }

        public bool HasFlag(Enum flag)
        {
            ArgumentNullException.ThrowIfNull(flag);

            if (GetType() != flag.GetType())
                throw new ArgumentException(SR.Format(SR.Argument_EnumTypeDoesNotMatch, flag.GetType(), GetType()));

            ulong flagsValue = flag.GetRawValue();
            return (GetRawValue() & flagsValue) == flagsValue;
        }

        public static bool IsDefined<TEnum>(TEnum value) where TEnum : struct, Enum
        {
            return IsDefinedPrimitive(GetEnumInfo(typeof(TEnum)), ((Enum)(object)value).GetRawValue());
        }

        private static bool IsDefinedPrimitive(EnumInfo enumInfo, ulong value)
        {
            ulong[] values = enumInfo.Values;

            // If the enum's values are all sequentially numbered starting from 0, then we can
            // just return if the requested index is in range.
            if (enumInfo.ValuesAreSequentialFromZero)
            {
                return value < (ulong)values.Length;
            }

            // Otherwise, search for the value.
            return FindDefinedIndex(values, value) >= 0;
        }

        public static bool IsDefined(Type enumType, object value)
        {
            ArgumentNullException.ThrowIfNull(enumType);
            return enumType.IsEnumDefined(value);
        }

        // Type.IsEnumDefined of .NET's RuntimeType.
        internal static bool IsEnumDefined(Type enumType, object value)
        {
            ArgumentNullException.ThrowIfNull(value);

            if (!enumType.IsEnum)
                throw new ArgumentException(SR.Arg_MustBeEnum, "enumType");

            // If the value is an Enum then we need to extract the underlying value from it
            Type valueType = value.GetType();
            if (valueType.IsEnum)
            {
                // The enum type must match this type.
                if (valueType != enumType)
                    throw new ArgumentException(SR.Format(SR.Arg_EnumAndObjectMustBeSameType, valueType, enumType));

                valueType = valueType.GetEnumUnderlyingType();
            }

            EnumInfo info = GetEnumInfo(enumType);

            // If a string is passed in, search the enum names with it.
            if (ReferenceEquals(valueType, typeof(string)))
                return Array.IndexOf(info.Names, (string)value) >= 0;

            // If an enum or integer value is passed in
            if (!IsIntegerType(valueType))
                throw new InvalidOperationException(SR.InvalidOperation_UnknownEnumType);

            if (!ReferenceEquals(info.UnderlyingType, valueType))
                throw new ArgumentException(SR.Format(SR.Arg_EnumUnderlyingTypeAndObjectMustBeSameType, valueType, info.UnderlyingType));

            return IsDefinedPrimitive(info, ToUInt64(value) & StorageMask(info.UnderlyingTypeCode));
        }

        private static int FindDefinedIndex(ulong[] values, ulong value)
        {
            // Binary searching has a higher constant overhead than linear searching.
            // For smaller enums, use IndexOf.
            // For larger enums, use BinarySearch.
            const int NumberOfValuesThreshold = 32; // This threshold can be tweaked over time as optimizations evolve.
            if (values.Length <= NumberOfValuesThreshold)
            {
                for (int i = 0; i < values.Length; i++)
                {
                    if (values[i] == value)
                    {
                        return i;
                    }
                }
                return -1;
            }

            int lo = 0;
            int hi = values.Length - 1;
            while (lo <= hi)
            {
                int i = (int)(((uint)hi + (uint)lo) >> 1);
                ulong current = values[i];
                if (current == value)
                {
                    return i;
                }
                if (current < value)
                {
                    lo = i + 1;
                }
                else
                {
                    hi = i - 1;
                }
            }
            return ~lo;
        }

        public static object Parse(Type enumType, string value) =>
            Parse(enumType, value, ignoreCase: false);

        public static object Parse(Type enumType, string value, bool ignoreCase)
        {
            ArgumentNullException.ThrowIfNull(value);
            TryParse(enumType, value, ignoreCase, throwOnFailure: true, out object result);
            return result;
        }

        public static TEnum Parse<TEnum>(string value) where TEnum : struct =>
            Parse<TEnum>(value, ignoreCase: false);

        public static TEnum Parse<TEnum>(string value, bool ignoreCase) where TEnum : struct
        {
            ArgumentNullException.ThrowIfNull(value);
            TryParse(value, ignoreCase, throwOnFailure: true, out TEnum result);
            return result;
        }

        public static bool TryParse(Type enumType, string value, out object result) =>
            TryParse(enumType, value, ignoreCase: false, out result);

        public static bool TryParse(Type enumType, string value, bool ignoreCase, out object result)
        {
            if (value is not null)
            {
                return TryParse(enumType, value, ignoreCase, throwOnFailure: false, out result);
            }

            result = null;
            return false;
        }

        private static bool TryParse(Type enumType, string value, bool ignoreCase, bool throwOnFailure, out object result)
        {
            // Validation on the enum type itself.  Failures here are considered non-parsing failures
            // and thus always throw rather than returning false.
            Type rt = ValidateRuntimeType(enumType);
            bool parsed = TryParseByValueOrName(rt, value, ignoreCase, throwOnFailure, out ulong storage);
            result = parsed ? InternalBoxEnum(rt, (long)storage) : null;
            return parsed;
        }

        public static bool TryParse<TEnum>(string value, out TEnum result) where TEnum : struct =>
            TryParse(value, ignoreCase: false, out result);

        public static bool TryParse<TEnum>(string value, bool ignoreCase, out TEnum result) where TEnum : struct
        {
            if (value is not null)
            {
                return TryParse(value, ignoreCase, throwOnFailure: false, out result);
            }

            result = default;
            return false;
        }

        private static bool TryParse<TEnum>(string value, bool ignoreCase, bool throwOnFailure, out TEnum result) where TEnum : struct
        {
            // Validation on the enum type itself.  Failures here are considered non-parsing failures
            // and thus always throw rather than returning false.
            if (!typeof(TEnum).IsEnum)
            {
                throw new ArgumentException(SR.Arg_MustBeEnum, nameof(TEnum));
            }

            if (TryParseByValueOrName(typeof(TEnum), value, ignoreCase, throwOnFailure, out ulong storage))
            {
                result = (TEnum)InternalBoxEnum(typeof(TEnum), (long)storage);
                return true;
            }

            result = default;
            return false;
        }

        // A number in the range of the underlying type, or names separated by commas; storage receives the bits.
        private static bool TryParseByValueOrName(Type enumType, string value, bool ignoreCase, bool throwOnFailure, out ulong storage)
        {
            EnumInfo info = GetEnumInfo(enumType);
            int start = 0;
            while (start < value.Length && char.IsWhiteSpace(value[start]))
            {
                start++;
            }

            if (start < value.Length)
            {
                char c = value[start];
                string trimmed = start == 0 ? value : value.Substring(start);

                if (!char.IsAsciiDigit(c) && c != '-' && c != '+')
                {
                    return TryParseByName(info, trimmed, ignoreCase, throwOnFailure, out storage);
                }

                Number.ParsingStatus status = TryParseUnderlying(info.UnderlyingTypeCode, trimmed, out storage);
                if (status == Number.ParsingStatus.OK)
                {
                    return true;
                }

                if (status != Number.ParsingStatus.Overflow)
                {
                    return TryParseByName(info, trimmed, ignoreCase, throwOnFailure, out storage);
                }

                if (throwOnFailure)
                {
                    Number.ThrowOverflowException(OverflowMessage(info.UnderlyingTypeCode));
                }
            }

            if (throwOnFailure)
            {
                ThrowInvalidEmptyParseArgument();
            }

            storage = 0;
            return false;
        }

        // The integer parse of .NET's TryParseBinaryIntegerStyle with a leading sign and trailing white space allowed,
        // in the invariant culture, into the storage bits of the underlying type.
        private static Number.ParsingStatus TryParseUnderlying(TypeCode typeCode, string value, out ulong storage)
        {
            storage = 0;
            bool isSigned = typeCode == TypeCode.SByte || typeCode == TypeCode.Int16 || typeCode == TypeCode.Int32 || typeCode == TypeCode.Int64;
            int bitCount = typeCode switch
            {
                TypeCode.SByte or TypeCode.Byte => 8,
                TypeCode.Int16 or TypeCode.UInt16 => 16,
                TypeCode.Int32 or TypeCode.UInt32 => 32,
                _ => 64,
            };
            int maxDigits = typeCode switch
            {
                TypeCode.SByte or TypeCode.Byte => 3,
                TypeCode.Int16 or TypeCode.UInt16 => 5,
                TypeCode.Int32 or TypeCode.UInt32 => 10,
                TypeCode.Int64 => 19,
                _ => 20,
            };

            Number.ParsingStatus status = Number.TryParseInteger(value, NumberStyles.AllowLeadingSign | NumberStyles.AllowTrailingWhite, NumberFormatInfo.InvariantInfo,
                                                                 maxDigits, bitCount, isSigned, out ulong magnitude, out bool isNegative);
            if (status != Number.ParsingStatus.OK)
            {
                return status;
            }

            if (isSigned)
            {
                ulong limit = isNegative ? 1UL << (bitCount - 1) : (1UL << (bitCount - 1)) - 1;
                if (magnitude > limit)
                {
                    return Number.ParsingStatus.Overflow;
                }
                storage = (isNegative ? 0 - magnitude : magnitude) & StorageMask(typeCode);
            }
            else
            {
                if (isNegative && magnitude != 0)
                {
                    return Number.ParsingStatus.Overflow;
                }
                if (bitCount < 64 && magnitude > (1UL << bitCount) - 1)
                {
                    return Number.ParsingStatus.Overflow;
                }
                storage = magnitude;
            }
            return Number.ParsingStatus.OK;
        }

        private static string OverflowMessage(TypeCode typeCode) => typeCode switch
        {
            TypeCode.SByte => SR.Overflow_SByte,
            TypeCode.Byte => SR.Overflow_Byte,
            TypeCode.Int16 => SR.Overflow_Int16,
            TypeCode.UInt16 => SR.Overflow_UInt16,
            TypeCode.Int32 => SR.Overflow_Int32,
            TypeCode.UInt32 => SR.Overflow_UInt32,
            TypeCode.Int64 => SR.Overflow_Int64,
            _ => SR.Overflow_UInt64,
        };

        private static bool TryParseByName(EnumInfo enumInfo, string originalValue, bool ignoreCase, bool throwOnFailure, out ulong result)
        {
            string[] enumNames = enumInfo.Names;
            ulong[] enumValues = enumInfo.Values;

            bool parsed = true;
            ulong localResult = 0;
            int position = 0;
            int length = originalValue.Length;
            while (position < length)
            {
                // Find the next separator.
                string subvalue;
                int endIndex = originalValue.IndexOf(EnumSeparatorChar, position);
                if (endIndex < 0)
                {
                    // No next separator; use the remainder as the next value.
                    subvalue = originalValue.Substring(position).Trim();
                    position = length;
                }
                else if (endIndex != length - 1)
                {
                    // Found a separator before the last char.
                    subvalue = originalValue.Substring(position, endIndex - position).Trim();
                    position = endIndex + 1;
                }
                else
                {
                    // Last char was a separator, which is invalid.
                    parsed = false;
                    break;
                }

                // Try to match this substring against each enum name
                bool success = false;
                for (int i = 0; i < enumNames.Length; i++)
                {
                    if (ignoreCase ? string.Equals(subvalue, enumNames[i], StringComparison.OrdinalIgnoreCase) : string.Equals(subvalue, enumNames[i]))
                    {
                        localResult |= enumValues[i];
                        success = true;
                        break;
                    }
                }

                if (!success)
                {
                    parsed = false;
                    break;
                }
            }

            if (parsed)
            {
                result = localResult;
                return true;
            }

            if (throwOnFailure)
            {
                throw new ArgumentException(SR.Format(SR.Arg_EnumValueNotFound, originalValue));
            }

            result = 0;
            return false;
        }

        internal static ulong ToUInt64(object value)
        {
            if (value is Enum enumValue)
            {
                // The sign extension .NET's unboxing to the underlying type gives.
                ulong raw = enumValue.GetRawValue();
                return enumValue.GetTypeCode() switch
                {
                    TypeCode.SByte => (ulong)(sbyte)(byte)raw,
                    TypeCode.Int16 => (ulong)(short)(ushort)raw,
                    TypeCode.Int32 => (ulong)(int)(uint)raw,
                    _ => raw,
                };
            }

            switch (Convert.GetTypeCode(value))
            {
                case TypeCode.SByte: return (ulong)(sbyte)value;
                case TypeCode.Byte: return (byte)value;
                case TypeCode.Int16: return (ulong)(short)value;
                case TypeCode.UInt16: return (ushort)value;
                case TypeCode.Int32: return (ulong)(int)value;
                case TypeCode.Int64: return (ulong)(long)value;
                case TypeCode.UInt32: return (uint)value;
                case TypeCode.UInt64: return (ulong)value;
                case TypeCode.Char: return (char)value;
            };

            throw CreateUnknownEnumTypeException();
        }

        // The value as a boxed value of the underlying type.
        internal object GetValue()
        {
            return StorageToUnderlying(GetEnumInfo(GetType()).UnderlyingTypeCode, GetRawValue());
        }

        public override bool Equals(object obj)
        {
            if (obj is null)
                return false;

            if (this == obj)
                return true;

            if (this.GetType() != obj.GetType())
                return false;

            return GetRawValue() == ((Enum)obj).GetRawValue();
        }

        // CONTRACT with the runtime: GetHashCode of enum types is implemented as GetHashCode of the underlying type.
        public override int GetHashCode()
        {
            return GetRawHashCode(GetEnumInfo(GetType()).UnderlyingTypeCode, GetRawValue());
        }

        // The hash code of the underlying type's value whose zero-extended bits are value.
        internal static int GetRawHashCode(TypeCode underlyingTypeCode, ulong value)
        {
            return underlyingTypeCode switch
            {
                TypeCode.SByte => ((sbyte)(byte)value).GetHashCode(),
                TypeCode.Byte => ((byte)value).GetHashCode(),
                TypeCode.Int16 => ((short)(ushort)value).GetHashCode(),
                TypeCode.UInt16 => ((ushort)value).GetHashCode(),
                TypeCode.Int32 => ((int)(uint)value).GetHashCode(),
                TypeCode.UInt32 => ((uint)value).GetHashCode(),
                TypeCode.Int64 => ((long)value).GetHashCode(),
                _ => value.GetHashCode(),
            };
        }

        public int CompareTo(object target)
        {
            if (target == this)
                return 0;

            if (target == null)
                return 1; // all values are greater than null

            if (GetType() != target.GetType())
                throw new ArgumentException(SR.Format(SR.Arg_EnumAndObjectMustBeSameType, target.GetType(), GetType()));

            return CompareRawValues(GetEnumInfo(GetType()).UnderlyingTypeCode, GetRawValue(), ((Enum)target).GetRawValue());
        }

        // Compares the underlying type's values whose zero-extended bits are left and right.
        internal static int CompareRawValues(TypeCode underlyingTypeCode, ulong left, ulong right)
        {
            switch (underlyingTypeCode)
            {
                case TypeCode.SByte: return ((sbyte)(byte)left).CompareTo((sbyte)(byte)right);
                case TypeCode.Int16: return ((short)(ushort)left).CompareTo((short)(ushort)right);
                case TypeCode.Int32: return ((int)(uint)left).CompareTo((int)(uint)right);
                case TypeCode.Int64: return ((long)left).CompareTo((long)right);
                case TypeCode.Byte: return ((byte)left).CompareTo((byte)right);
                case TypeCode.UInt16: return ((ushort)left).CompareTo((ushort)right);
                case TypeCode.UInt32: return ((uint)left).CompareTo((uint)right);
                default: return left.CompareTo(right);
            }
        }

        public override string ToString()
        {
            EnumInfo enumInfo = GetEnumInfo(GetType());
            ulong value = GetRawValue();
            string result = enumInfo.HasFlagsAttribute ?
                FormatFlagNames(enumInfo, value) :
                GetName(enumInfo, value);
            return result ?? StorageToDecimalString(enumInfo.UnderlyingTypeCode, value);
        }

        public string ToString(string format)
        {
            if (string.IsNullOrEmpty(format))
            {
                return ToString();
            }

            if (format.Length == 1)
            {
                return ToString(GetEnumInfo(GetType()), format[0], GetRawValue());
            }

            throw CreateInvalidFormatSpecifierException();
        }

        public string ToString(IFormatProvider provider) =>
            ToString();

        public string ToString(string format, IFormatProvider provider) =>
            ToString(format);

        private static string ToString(EnumInfo enumInfo, char format, ulong value)
        {
            string result;
            switch (format | 0x20)
            {
                case 'g':
                    result = enumInfo.HasFlagsAttribute ? FormatFlagNames(enumInfo, value) : GetName(enumInfo, value);
                    if (result is null)
                    {
                        goto case 'd';
                    }
                    break;

                case 'd':
                    result = StorageToDecimalString(enumInfo.UnderlyingTypeCode, value);
                    break;

                case 'x':
                    result = FormatNumberAsHex(enumInfo.UnderlyingTypeCode, value);
                    break;

                case 'f':
                    result = FormatFlagNames(enumInfo, value);
                    if (result is null)
                    {
                        goto case 'd';
                    }
                    break;

                default:
                    throw CreateInvalidFormatSpecifierException();
            };

            return result;
        }

        // The storage bits as upper-case hexadecimal digits, two per byte of the underlying type.
        private static string FormatNumberAsHex(TypeCode typeCode, ulong value)
        {
            int digits = typeCode switch
            {
                TypeCode.SByte or TypeCode.Byte => 2,
                TypeCode.Int16 or TypeCode.UInt16 => 4,
                TypeCode.Int32 or TypeCode.UInt32 => 8,
                _ => 16,
            };
            const string HexDigits = "0123456789ABCDEF";
            char[] chars = new char[digits];
            for (int i = digits - 1; i >= 0; i--)
            {
                chars[i] = HexDigits[(int)(value & 0xF)];
                value >>= 4;
            }
            return new string(chars);
        }

        public static string Format(Type enumType, object value, string format)
        {
            ArgumentNullException.ThrowIfNull(value);
            ArgumentNullException.ThrowIfNull(format);

            Type rtType = ValidateRuntimeType(enumType);

            Type valueType = value.GetType();
            if (valueType.IsEnum)
            {
                // If the value is an enum type, then it must be equivalent to the specified type.
                if (valueType != rtType)
                    throw new ArgumentException(SR.Format(SR.Arg_EnumAndObjectMustBeSameType, valueType, rtType));

                // If the format isn't empty, just delegate to ToString(format). The length check is necessary
                // here for compat, as Enum.Format prohibits a null or empty format whereas ToString(string) allows it.
                if (format.Length == 1)
                    return ((Enum)value).ToString(format);
            }
            else
            {
                // The value isn't an enum type. It's either an underlying type or it's invalid,
                // and as an underlying type, it must match the underlying type of the enum type.
                Type underlyingType = GetUnderlyingType(rtType);
                if (valueType != underlyingType)
                    throw new ArgumentException(SR.Format(SR.Arg_EnumFormatUnderlyingTypeAndObjectMustBeSameType, valueType, underlyingType));

                // If the format isn't empty, delegate to ToString with the format.
                if (format.Length == 1)
                {
                    EnumInfo info = GetEnumInfo(rtType);
                    return ToString(info, format[0], ToUInt64(value) & StorageMask(info.UnderlyingTypeCode));
                }
            }

            throw CreateInvalidFormatSpecifierException();
        }

        private static string FormatFlagNames(EnumInfo enumInfo, ulong resultValue)
        {
            string[] names = enumInfo.Names;
            ulong[] values = enumInfo.Values;

            string result = GetSingleFlagsEnumNameForValue(resultValue, names, values, out int index);
            if (result is null)
            {
                // With a ulong result value, regardless of the enum's base type, the maximum
                // possible number of consistent name/values we could have is 64, since every
                // value is made up of one or more bits, and when we see values and incorporate
                // their names, we effectively switch off those bits.
                int[] foundItems = new int[64];
                if (TryFindFlagsNames(resultValue, names, values, index, foundItems, out int foundItemsCount))
                {
                    StringBuilder builder = new StringBuilder();
                    for (int i = foundItemsCount - 1; i >= 0; i--)
                    {
                        builder.Append(names[foundItems[i]]);
                        if (i != 0)
                        {
                            builder.Append(EnumSeparatorChar).Append(' ');
                        }
                    }
                    result = builder.ToString();
                }
            }

            return result;
        }

        private static string GetSingleFlagsEnumNameForValue(ulong resultValue, string[] names, ulong[] values, out int index)
        {
            // Values are sorted, so if the incoming value is 0, we can check to see whether
            // the first entry matches it, in which case we can return its name; otherwise,
            // we can just return "0".
            if (resultValue == 0)
            {
                index = 0;
                return values.Length > 0 && values[0] == 0 ?
                    names[0] :
                    "0";
            }

            // Walk from largest to smallest. It's common to have a flags enum with a single
            // value that matches a single entry, in which case we can just return the existing
            // name string.
            int i;
            for (i = values.Length - 1; (uint)i < (uint)values.Length; i--)
            {
                if (values[i] <= resultValue)
                {
                    if (values[i] == resultValue)
                    {
                        index = i;
                        return names[i];
                    }

                    break;
                }
            }

            index = i;
            return null;
        }

        private static bool TryFindFlagsNames(ulong resultValue, string[] names, ulong[] values, int index, int[] foundItems, out int foundItemsCount)
        {
            // Now look for multiple matches, storing the indices of the values
            // into our span.
            foundItemsCount = 0;

            while (true)
            {
                if ((uint)index >= (uint)values.Length)
                {
                    break;
                }

                ulong currentValue = values[index];
                if (index == 0 && currentValue == 0)
                {
                    break;
                }

                if ((resultValue & currentValue) == currentValue)
                {
                    resultValue &= ~currentValue;
                    foundItems[foundItemsCount] = index;
                    foundItemsCount++;
                    if (resultValue == 0)
                    {
                        break;
                    }
                }

                index--;
            }

            // If we exhausted looking through all the values and we still have
            // a non-zero result, we couldn't match the result to only named values.
            // In that case, we return null and let the call site just generate
            // a string for the integral value if it desires.
            return resultValue == 0;
        }

        private static void ThrowInvalidEmptyParseArgument() =>
            throw new ArgumentException(SR.Arg_MustContainEnumInfo, "value");

        private static FormatException CreateInvalidFormatSpecifierException() =>
            new FormatException(SR.Format_InvalidEnumFormatSpecification);

        private static InvalidOperationException CreateUnknownEnumTypeException() =>
            new InvalidOperationException(SR.InvalidOperation_UnknownEnumType);

        public TypeCode GetTypeCode() => GetEnumInfo(GetType()).UnderlyingTypeCode;

        bool IConvertible.ToBoolean(IFormatProvider provider) => Convert.ToBoolean(GetValue());
        char IConvertible.ToChar(IFormatProvider provider) => Convert.ToChar(GetValue());
        sbyte IConvertible.ToSByte(IFormatProvider provider) => Convert.ToSByte(GetValue());
        byte IConvertible.ToByte(IFormatProvider provider) => Convert.ToByte(GetValue());
        short IConvertible.ToInt16(IFormatProvider provider) => Convert.ToInt16(GetValue());
        ushort IConvertible.ToUInt16(IFormatProvider provider) => Convert.ToUInt16(GetValue());
        int IConvertible.ToInt32(IFormatProvider provider) => Convert.ToInt32(GetValue());
        uint IConvertible.ToUInt32(IFormatProvider provider) => Convert.ToUInt32(GetValue());
        long IConvertible.ToInt64(IFormatProvider provider) => Convert.ToInt64(GetValue());
        ulong IConvertible.ToUInt64(IFormatProvider provider) => Convert.ToUInt64(GetValue());
        float IConvertible.ToSingle(IFormatProvider provider) => Convert.ToSingle(GetValue());
        double IConvertible.ToDouble(IFormatProvider provider) => Convert.ToDouble(GetValue());
        decimal IConvertible.ToDecimal(IFormatProvider provider) => Convert.ToDecimal(GetValue());
        DateTime IConvertible.ToDateTime(IFormatProvider provider) => throw new InvalidCastException(SR.Format(SR.InvalidCast_FromTo, "Enum", "DateTime"));
        object IConvertible.ToType(Type type, IFormatProvider provider) => Convert.DefaultToType(this, type, provider);

        public static object ToObject(Type enumType, object value)
        {
            ArgumentNullException.ThrowIfNull(value);

            // An enum converts through its underlying value, which .NET reads by unboxing it as the underlying type.
            if (value is Enum enumValue)
            {
                value = enumValue.GetValue();
            }

            switch (Convert.GetTypeCode(value))
            {
                case TypeCode.Int32: return ToObject(enumType, (int)value);
                case TypeCode.SByte: return ToObject(enumType, (sbyte)value);
                case TypeCode.Int16: return ToObject(enumType, (short)value);
                case TypeCode.Int64: return ToObject(enumType, (long)value);
                case TypeCode.UInt32: return ToObject(enumType, (uint)value);
                case TypeCode.Byte: return ToObject(enumType, (byte)value);
                case TypeCode.UInt16: return ToObject(enumType, (ushort)value);
                case TypeCode.UInt64: return ToObject(enumType, (ulong)value);
                case TypeCode.Char: return InternalBoxEnum(ValidateRuntimeType(enumType), (char)value);
                case TypeCode.Boolean: return ToObject(enumType, (bool)value ? 1L : 0L);
            };

            throw new ArgumentException(SR.Arg_MustBeEnumBaseTypeOrEnum, nameof(value));
        }

        public static object ToObject(Type enumType, sbyte value) =>
            InternalBoxEnum(ValidateRuntimeType(enumType), value);

        public static object ToObject(Type enumType, short value) =>
            InternalBoxEnum(ValidateRuntimeType(enumType), value);

        public static object ToObject(Type enumType, int value) =>
            InternalBoxEnum(ValidateRuntimeType(enumType), value);

        public static object ToObject(Type enumType, byte value) =>
            InternalBoxEnum(ValidateRuntimeType(enumType), value);

        public static object ToObject(Type enumType, ushort value) =>
            InternalBoxEnum(ValidateRuntimeType(enumType), value);

        public static object ToObject(Type enumType, uint value) =>
            InternalBoxEnum(ValidateRuntimeType(enumType), value);

        public static object ToObject(Type enumType, long value) =>
            InternalBoxEnum(ValidateRuntimeType(enumType), value);

        public static object ToObject(Type enumType, ulong value) =>
            InternalBoxEnum(ValidateRuntimeType(enumType), unchecked((long)value));

        private static bool AreSequentialFromZero(ulong[] values)
        {
            for (int i = 0; i < values.Length; i++)
            {
                if (values[i] != (ulong)i)
                {
                    return false;
                }
            }

            return true;
        }

        private static bool AreSorted(ulong[] values)
        {
            for (int i = 1; i < values.Length; i++)
            {
                if (values[i - 1] > values[i])
                {
                    return false;
                }
            }

            return true;
        }
    }
}

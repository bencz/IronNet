// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/coreclr/System.Private.CoreLib/src/System/Collections/Generic/ComparerHelpers.cs
// (adapted for IronNet: the comparer is created through reflection in place of
// RuntimeType.CreateInstanceForAnotherGenericParameter).

namespace System.Collections.Generic
{
    internal static class ComparerHelpers
    {
        internal static object CreateDefaultComparer(Type type)
        {
            Type comparerType;
            if (typeof(IComparable<>).MakeGenericType(type).IsAssignableFrom(type))
            {
                comparerType = typeof(GenericComparer<>).MakeGenericType(type);
            }
            else if (type.IsGenericType && type.GetGenericTypeDefinition() == typeof(Nullable<>))
            {
                comparerType = typeof(NullableComparer<>).MakeGenericType(type.GetGenericArguments()[0]);
            }
            else if (type.IsEnum)
            {
                comparerType = typeof(EnumComparer<>).MakeGenericType(type);
            }
            else
            {
                comparerType = typeof(ObjectComparer<>).MakeGenericType(type);
            }
            return comparerType.GetConstructor(Type.EmptyTypes).Invoke(null);
        }

        internal static object CreateDefaultEqualityComparer(Type type)
        {
            Type comparerType;
            if (ReferenceEquals(type, typeof(string)))
            {
                return new StringEqualityComparer();
            }
            else if (typeof(IEquatable<>).MakeGenericType(type).IsAssignableFrom(type))
            {
                comparerType = typeof(GenericEqualityComparer<>).MakeGenericType(type);
            }
            else if (type.IsGenericType && type.GetGenericTypeDefinition() == typeof(Nullable<>))
            {
                comparerType = typeof(NullableEqualityComparer<>).MakeGenericType(type.GetGenericArguments()[0]);
            }
            else if (type.IsEnum)
            {
                comparerType = typeof(EnumEqualityComparer<>).MakeGenericType(type);
            }
            else
            {
                comparerType = typeof(ObjectEqualityComparer<>).MakeGenericType(type);
            }
            return comparerType.GetConstructor(Type.EmptyTypes).Invoke(null);
        }
    }
}

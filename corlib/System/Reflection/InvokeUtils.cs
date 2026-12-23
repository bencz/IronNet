// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Reflection/InvokeUtils.cs,
// src/libraries/System.Private.CoreLib/src/System/RuntimeType.cs (CheckValue, TryChangeType) and
// src/libraries/System.Private.CoreLib/src/System/Reflection/MethodBase.cs (ValidateInvokeTarget)
// (adapted for IronNet: the checks MethodBase.Invoke makes before the runtime calls the method; primitive types are
// told apart by Type, not CorElementType; no binder, pointers or byref-like types).

namespace System.Reflection
{
    internal static class InvokeUtils
    {
        internal static void ValidateInvokable(MethodBase method)
        {
            if (method.ContainsGenericParameters)
            {
                throw new InvalidOperationException(SR.Arg_UnboundGenParam);
            }
        }

        internal static void ValidateInvokeTarget(MethodBase method, object target)
        {
            if (method.IsStatic)
            {
                return;
            }
            if (target == null)
            {
                throw new TargetException(SR.RFLCT_Targ_StatMethReqTarg);
            }
            if (!method.DeclaringType.IsInstanceOfType(target))
            {
                throw new TargetException(SR.Format(SR.RFLCT_Targ_ITargMismatch_WithType, method.DeclaringType, target.GetType()));
            }
        }

        // The arguments to pass for the parameters of signature: a copy, with each value converted to its parameter's
        // type where .NET converts it (an enum and its underlying type, primitive widening). The runtime writes the
        // values of byref parameters back into the copy; CopyBack returns them to the caller's array.
        internal static object[] CheckArguments(ParameterInfo[] signature, object[] parameters, out bool hasByRef)
        {
            hasByRef = false;
            int count = parameters == null ? 0 : parameters.Length;
            if (count != signature.Length)
            {
                throw new TargetParameterCountException(SR.Arg_ParmCnt);
            }
            if (count == 0)
            {
                return parameters;
            }

            object[] arguments = new object[count];
            for (int i = 0; i < count; i++)
            {
                Type parameterType = signature[i].ParameterType;
                hasByRef |= parameterType.IsByRef;
                arguments[i] = CheckValue(parameters[i], parameterType);
            }
            return arguments;
        }

        internal static void CopyBack(ParameterInfo[] signature, object[] arguments, object[] parameters)
        {
            for (int i = 0; i < arguments.Length; i++)
            {
                if (signature[i].ParameterType.IsByRef)
                {
                    parameters[i] = arguments[i];
                }
            }
        }

        private static object CheckValue(object value, Type type)
        {
            if (type.IsByRef)
            {
                // A byref takes a value of its element type, or null for the default value, without conversion.
                if (value == null || type.GetElementType().IsInstanceOfType(value))
                {
                    return value;
                }
                throw new ArgumentException(SR.Format(SR.Arg_ObjObjEx, value.GetType(), type));
            }

            if (value == null || type.IsInstanceOfType(value))
            {
                return value;
            }

            Type valueType = value.GetType();
            if ((type.IsPrimitive || type.IsEnum) && (valueType.IsPrimitive || valueType.IsEnum))
            {
                Type source = valueType.IsEnum ? valueType.GetEnumUnderlyingType() : valueType;
                Type destination = type.IsEnum ? type.GetEnumUnderlyingType() : type;
                if (source == destination || Array.CanPrimitiveWiden(source, destination))
                {
                    return ConvertOrWiden(valueType, value, type, destination);
                }
            }
            throw new ArgumentException(SR.Format(SR.Arg_ObjObjEx, valueType, type));
        }

        // value converted to dstType, whose primitive (its underlying type for an enum) is dstPrimitive.
        private static object ConvertOrWiden(Type srcType, object value, Type dstType, Type dstPrimitive)
        {
            if (dstPrimitive == typeof(bool))
            {
                return Convert.ToBoolean(value);
            }
            if (dstPrimitive == typeof(float))
            {
                return srcType == typeof(char) ? (float)(char)value : Convert.ToSingle(value);
            }
            if (dstPrimitive == typeof(double))
            {
                return srcType == typeof(char) ? (double)(char)value : Convert.ToDouble(value);
            }

            object primitive;
            if (dstPrimitive == typeof(char))
            {
                primitive = Convert.ToChar(value);
            }
            else if (dstPrimitive == typeof(sbyte))
            {
                primitive = Convert.ToSByte(value);
            }
            else if (dstPrimitive == typeof(short))
            {
                primitive = Convert.ToInt16(value);
            }
            else if (dstPrimitive == typeof(int))
            {
                primitive = Convert.ToInt32(value);
            }
            else if (dstPrimitive == typeof(long))
            {
                primitive = Convert.ToInt64(value);
            }
            else if (dstPrimitive == typeof(byte))
            {
                primitive = Convert.ToByte(value);
            }
            else if (dstPrimitive == typeof(ushort))
            {
                primitive = Convert.ToUInt16(value);
            }
            else if (dstPrimitive == typeof(uint))
            {
                primitive = Convert.ToUInt32(value);
            }
            else if (dstPrimitive == typeof(ulong))
            {
                primitive = dstType.IsEnum ? (object)(long)Convert.ToUInt64(value) : Convert.ToUInt64(value);
            }
            else
            {
                throw new NotSupportedException();
            }
            return dstType.IsEnum ? Enum.ToObject(dstType, primitive) : primitive;
        }
    }
}

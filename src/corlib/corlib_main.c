/*
 * IronNet CLR Interpreter
 * corlib/corlib_main.c - Internal call registration
 */

#include "iron/corlib.h"
#include <string.h>
#include <stdio.h>

/* External declarations for internal calls from other files */

/* string.c */
extern iron_result_t icall_String_get_Length(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_String_get_Chars(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_String_ctor_CharCount(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_String_ctor_CharArray(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_String_ctor_CharArrayRange(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_String_ctor_CharPointer(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_String_ctor_CharPointerRange(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);

/* string.c: System.SpanHelpers */
extern iron_result_t icall_SpanHelpers_Memmove(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_SpanHelpers_Fill(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_SpanHelpers_IndexOfChar(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_SpanHelpers_LastIndexOfChar(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_SpanHelpers_IndexOfAnyChar(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_SpanHelpers_LastIndexOfAnyChar(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_SpanHelpers_IndexOfSequence(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_SpanHelpers_LastIndexOfSequence(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_SpanHelpers_SequenceCompareTo(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Interop_GetRandomBytes(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_SpanHelpers_EqualsIgnoreCaseAsciiPrefix(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_SpanHelpers_IndexOfAsciiCaseChange(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_SpanHelpers_ChangeCaseAscii(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_SpanHelpers_ComputeHash(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);

/* reflection.c: delegates */
extern iron_result_t icall_Delegate_GetMethodCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Delegate_BindCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);

/* environment.c: Stopwatch */
extern iron_result_t icall_Stopwatch_GetTimestamp(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);

/* object.c */
extern iron_result_t icall_Object_GetType(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Object_GetHashCode(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Object_Equals(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Object_MemberwiseClone(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);

/* valuetype.c */
extern iron_result_t icall_ValueType_EqualsInternal(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_ValueType_GetHashCodeInternal(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);

/* console.c */
extern iron_result_t icall_ConsolePal_WriteString(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_ConsolePal_WriteBytes(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_ConsolePal_ReadBytes(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);

/* math.c */
extern iron_result_t icall_Math_Abs_Double(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Math_Sin(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Math_Cos(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Math_Tan(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Math_Sqrt(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Math_Pow(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Math_Log(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Math_Log10(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Math_Exp(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Math_Floor(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Math_Ceiling(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Math_Round(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Math_Asin(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Math_Acos(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Math_Atan(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Math_Atan2(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Math_Sinh(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Math_Cosh(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Math_Tanh(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Math_Truncate(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);

/* int32.c */
extern iron_result_t icall_Number_Int64ToDecStrInvariant(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Number_UInt64ToDecStr(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);

/* floating.c */
extern iron_result_t icall_Number_FormatDigits(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Number_DigitsToDouble(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);

/* reflection.c */
extern iron_result_t icall_Assembly_GetExecutingAssembly(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Assembly_GetCallingAssembly(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Assembly_GetEntryAssembly(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Assembly_GetAssembly(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeAssembly_GetSimpleName(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeAssembly_GetCultureName(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeAssembly_GetVersionCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeAssembly_GetPublicKeyCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeAssembly_LoadCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_AssemblyNameHelpers_ComputePublicKeyTokenCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeAssembly_get_Location(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeAssembly_GetTypes(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeAssembly_GetTypeCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_GetMethodsCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_GetConstructors(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_GetFields(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_GetProperties(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_GetEvents(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_GetNestedTypes(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_IsAssignableFrom(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_IsInstanceOfType(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeMethodInfo_get_Name(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeMethodInfo_get_DeclaringType(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeMethodInfo_get_Attributes(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeMethodInfo_get_ReturnType(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeMethodInfo_get_ContainsGenericParameters(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeMethodInfo_get_IsGenericMethod(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeMethodInfo_get_IsGenericMethodDefinition(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeMethodInfo_GetGenericArguments(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeMethodInfo_GetGenericMethodDefinition(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeMethodInfo_MakeGenericMethod(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeMethodInfo_GetParameters(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeMethodInfo_Invoke(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeFieldInfo_get_Name(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeFieldInfo_get_DeclaringType(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeFieldInfo_get_FieldType(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeFieldInfo_get_Attributes(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeFieldInfo_GetValue(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeFieldInfo_SetValue(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeParameterInfo_get_Name(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeParameterInfo_get_ParameterType(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeParameterInfo_get_Position(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeParameterInfo_get_IsOptional(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeParameterInfo_get_DefaultValue(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimePropertyInfo_get_Name(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimePropertyInfo_get_DeclaringType(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimePropertyInfo_get_PropertyType(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimePropertyInfo_get_CanRead(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimePropertyInfo_get_CanWrite(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimePropertyInfo_GetGetMethod(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimePropertyInfo_GetSetMethod(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimePropertyInfo_GetIndexParameters(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeEventInfo_get_Name(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeEventInfo_get_DeclaringType(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeEventInfo_get_Attributes(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeEventInfo_get_EventHandlerType(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeEventInfo_GetAddMethod(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeEventInfo_GetRemoveMethod(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeEventInfo_GetRaiseMethod(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);

/* environment.c */
extern iron_result_t icall_Environment_get_TickCount(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Environment_get_CurrentDirectory(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Environment_GetUtcNowTicks(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_DateTime_GetLocalUtcOffsetCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_BitConverter_IsLittleEndianCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Environment_Exit(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Environment_FailFastCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_DebugProvider_WriteCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);

/* array.c */
extern iron_result_t icall_Array_get_Length(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Array_get_Rank(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Array_GetLength(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Array_GetLowerBound(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Array_GetUpperBound(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Array_CanPrimitiveWiden(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Array_Copy(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Array_GetValue(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Array_SetValue(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Array_CreateInstanceCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);

/* gc.c */
extern iron_result_t icall_GC_Collect(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_GC_GetTotalMemory(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_GC_SuppressFinalize(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_GC_ReRegisterForFinalize(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_GC_WaitForPendingFinalizers(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);

/* type.c */
extern iron_result_t icall_Type_GetTypeFromHandle(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_TypeHandleCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_NameCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_NamespaceCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_ToStringCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_get_BaseType(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_get_DeclaringType(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_get_Attributes(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_get_IsClass(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_get_IsValueType(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_get_IsInterface(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_get_IsArray(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_GetEnumUnderlyingTypeCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_get_IsEnum(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Enum_GetEnumRawValues(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Enum_GetEnumRawNames(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Enum_HasFlagsAttributeCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Enum_GetRawValue(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Enum_InternalBoxEnum(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_get_HasElementType(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_get_IsPointer(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_get_IsByRef(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_get_IsGenericType(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_get_IsGenericTypeDefinition(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_get_IsGenericParameter(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_get_ContainsGenericParameters(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_get_GenericParameterPosition(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_get_GenericParameterAttributes(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_get_DeclaringMethod(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_GetElementType(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_GetArrayRank(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_GetGenericArguments(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_GetGenericParameterConstraints(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_GetGenericTypeDefinitionCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_GetInterfaces(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_MakeGenericType(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_MakeSZArrayTypeCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_MakeArrayTypeCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_IsSZArrayCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_MakePointerTypeCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Type_MakeByRefTypeCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);

/* enum.c */

/* runtime_helpers.c */
extern iron_result_t icall_RuntimeHelpers_InitializeArray(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeHelpers_RunClassConstructorCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_RuntimeHelpers_TryEnsureSufficientExecutionStack(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);

/* threading.c */
extern iron_result_t icall_Interlocked_Increment_Int32(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Interlocked_Increment_Int64(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Interlocked_Decrement_Int32(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Interlocked_Decrement_Int64(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Interlocked_Exchange_Int32(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Interlocked_Exchange_Int64(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Interlocked_Exchange_Object(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Interlocked_CompareExchange_Int32(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Interlocked_CompareExchange_Int64(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Interlocked_CompareExchange_Object(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Interlocked_Add_Int32(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Interlocked_Add_Int64(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Interlocked_MemoryBarrier(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Thread_Sleep(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Thread_StartInternal(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Thread_GetIsAliveInternal(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Thread_GetIsBackgroundCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Thread_SetIsBackgroundCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Thread_JoinInternal(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Thread_GetCurrentThreadInternal(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Monitor_Enter(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Monitor_Exit(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Monitor_TryEnter(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Monitor_IsEnteredCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Monitor_Wait(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Monitor_Pulse(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Monitor_PulseAll(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);

/* marshal.c */
extern iron_result_t icall_Marshal_SizeOfCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Marshal_AllocHGlobalCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Marshal_FreeHGlobal(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Marshal_CopyToNative(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Marshal_CopyFromNative(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Marshal_PtrToStringAnsiCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Marshal_PtrToStringUniCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Marshal_StringToHGlobalAnsiCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Marshal_StringToHGlobalUniCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Marshal_GetLastWin32Error(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_Marshal_ContainsReferencesCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_GCHandle_InternalAlloc(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_GCHandle_InternalFree(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_GCHandle_InternalGet(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_GCHandle_InternalSet(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_GCHandle_InternalGetHandleType(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_GCHandle_InternalAddrOfPinnedObject(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);

/* string.c (additional) */
extern iron_result_t icall_String_Equals(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_String_FastAllocateString(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_String_InternCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);
extern iron_result_t icall_String_IsInternedCore(iron_exec_context_t*, iron_stack_value_t*, iron_u32, iron_stack_value_t*);

/* ============================================================================
 * Internal Call Registration Table
 * ============================================================================ */

typedef struct {
    const char *type_name;
    const char *method_name;
    const char *signature;
    iron_internal_call_fn fn;
} icall_entry_t;

static const icall_entry_t g_icall_table[] = {
    /* System.Object */
    { "System.Object", "GetType", "", icall_Object_GetType },
    { "System.Object", "GetHashCode", "", icall_Object_GetHashCode },
    { "System.Object", "Equals", "System.Object", icall_Object_Equals },
    { "System.Object", "MemberwiseClone", "", icall_Object_MemberwiseClone },
    { "System.Runtime.CompilerServices.RuntimeHelpers", "GetHashCode", "System.Object", icall_Object_GetHashCode },
    { "System.Delegate", "GetMethodCore", "", icall_Delegate_GetMethodCore },
    { "System.Delegate", "BindCore", "System.Type,System.Object,System.Reflection.MethodInfo", icall_Delegate_BindCore },

    /* System.ValueType */
    { "System.ValueType", "EqualsInternal", "System.Object", icall_ValueType_EqualsInternal },
    { "System.ValueType", "GetHashCodeInternal", "", icall_ValueType_GetHashCodeInternal },

    /* System.String */
    { "System.String", ".ctor", "System.Char,System.Int32", icall_String_ctor_CharCount },
    { "System.String", ".ctor", "System.Char[]", icall_String_ctor_CharArray },
    { "System.String", ".ctor", "System.Char[],System.Int32,System.Int32", icall_String_ctor_CharArrayRange },
    { "System.String", ".ctor", "System.Char*", icall_String_ctor_CharPointer },
    { "System.String", ".ctor", "System.Char*,System.Int32,System.Int32", icall_String_ctor_CharPointerRange },
    { "System.String", "get_Length", "", icall_String_get_Length },
    { "System.String", "get_Chars", "System.Int32", icall_String_get_Chars },
    { "System.String", "Equals", "System.String,System.String", icall_String_Equals },
    { "System.String", "FastAllocateString", "System.Int32", icall_String_FastAllocateString },
    { "System.String", "InternCore", "System.String", icall_String_InternCore },
    { "System.String", "IsInternedCore", "System.String", icall_String_IsInternedCore },

    { "System.SpanHelpers", "Memmove", "System.Byte*,System.Byte*,System.Int64", icall_SpanHelpers_Memmove },
    { "System.SpanHelpers", "Fill", "System.Char*,System.Char,System.Int32", icall_SpanHelpers_Fill },
    { "System.SpanHelpers", "IndexOfChar", "System.Char*,System.Char,System.Int32", icall_SpanHelpers_IndexOfChar },
    { "System.SpanHelpers", "LastIndexOfChar", "System.Char*,System.Char,System.Int32", icall_SpanHelpers_LastIndexOfChar },
    { "System.SpanHelpers", "IndexOfAnyChar", "System.Char*,System.Int32,System.Char*,System.Int32", icall_SpanHelpers_IndexOfAnyChar },
    { "System.SpanHelpers", "LastIndexOfAnyChar", "System.Char*,System.Int32,System.Char*,System.Int32", icall_SpanHelpers_LastIndexOfAnyChar },
    { "System.SpanHelpers", "IndexOfSequence", "System.Char*,System.Int32,System.Char*,System.Int32", icall_SpanHelpers_IndexOfSequence },
    { "System.SpanHelpers", "LastIndexOfSequence", "System.Char*,System.Int32,System.Char*,System.Int32", icall_SpanHelpers_LastIndexOfSequence },
    { "System.SpanHelpers", "SequenceCompareTo", "System.Char*,System.Int32,System.Char*,System.Int32", icall_SpanHelpers_SequenceCompareTo },
    { "System.SpanHelpers", "EqualsIgnoreCaseAsciiPrefix", "System.Char*,System.Char*,System.Int32", icall_SpanHelpers_EqualsIgnoreCaseAsciiPrefix },
    { "System.SpanHelpers", "IndexOfAsciiCaseChange", "System.Char*,System.Int32,System.Boolean", icall_SpanHelpers_IndexOfAsciiCaseChange },
    { "System.SpanHelpers", "ChangeCaseAscii", "System.Char*,System.Char*,System.Int32,System.Boolean", icall_SpanHelpers_ChangeCaseAscii },
    { "System.SpanHelpers", "ComputeHash", "System.Char*,System.Int32,System.UInt64", icall_SpanHelpers_ComputeHash },
    { "System.Interop", "GetRandomBytes", "System.Byte*,System.Int32", icall_Interop_GetRandomBytes },
    
    /* System.Int32 */
    { "System.Number", "Int64ToDecStrInvariant", "System.Int64", icall_Number_Int64ToDecStrInvariant },
    { "System.Number", "UInt64ToDecStr", "System.UInt64", icall_Number_UInt64ToDecStr },

    /* System.Single and System.Double */
    { "System.Number", "FormatDigits", "System.Double,System.Boolean,System.Int32,System.Boolean,System.Byte[],System.Int32&", icall_Number_FormatDigits },
    { "System.Number", "DigitsToDouble", "System.Byte[],System.Int32,System.Int32,System.Boolean", icall_Number_DigitsToDouble },

    /* System.Reflection.Assembly */
    { "System.Reflection.Assembly", "GetExecutingAssembly", "", icall_Assembly_GetExecutingAssembly },
    { "System.Reflection.Assembly", "GetCallingAssembly", "", icall_Assembly_GetCallingAssembly },
    { "System.Reflection.Assembly", "GetEntryAssembly", "", icall_Assembly_GetEntryAssembly },
    { "System.Reflection.Assembly", "GetAssemblyCore", "System.Type", icall_Assembly_GetAssembly },
    { "System.Reflection.RuntimeAssembly", "GetSimpleName", "", icall_RuntimeAssembly_GetSimpleName },
    { "System.Reflection.RuntimeAssembly", "GetCultureName", "", icall_RuntimeAssembly_GetCultureName },
    { "System.Reflection.RuntimeAssembly", "GetVersionCore", "", icall_RuntimeAssembly_GetVersionCore },
    { "System.Reflection.RuntimeAssembly", "GetPublicKeyCore", "", icall_RuntimeAssembly_GetPublicKeyCore },
    { "System.Reflection.RuntimeAssembly", "LoadCore", "System.String,System.String,System.Int32,System.Int32,System.Int32,System.Int32", icall_RuntimeAssembly_LoadCore },
    { "System.Reflection.AssemblyNameHelpers", "ComputePublicKeyTokenCore", "System.Byte[],System.Byte[]", icall_AssemblyNameHelpers_ComputePublicKeyTokenCore },
    { "System.Reflection.RuntimeAssembly", "get_Location", "", icall_RuntimeAssembly_get_Location },
    { "System.Reflection.RuntimeAssembly", "GetTypes", "", icall_RuntimeAssembly_GetTypes },
    { "System.Reflection.RuntimeAssembly", "GetTypeCore", "System.String,System.Boolean", icall_RuntimeAssembly_GetTypeCore },
    { "System.Type", "GetMethodsCore", "System.Reflection.BindingFlags", icall_Type_GetMethodsCore },
    { "System.Type", "GetConstructors", "System.Reflection.BindingFlags", icall_Type_GetConstructors },
    { "System.Type", "GetFields", "System.Reflection.BindingFlags", icall_Type_GetFields },
    { "System.Type", "GetProperties", "System.Reflection.BindingFlags", icall_Type_GetProperties },
    { "System.Type", "GetEvents", "System.Reflection.BindingFlags", icall_Type_GetEvents },
    { "System.Type", "GetNestedTypes", "System.Reflection.BindingFlags", icall_Type_GetNestedTypes },
    { "System.Type", "IsAssignableFrom", "System.Type", icall_Type_IsAssignableFrom },
    { "System.Type", "IsInstanceOfType", "System.Object", icall_Type_IsInstanceOfType },
    { "System.Reflection.RuntimeMethodInfo", "get_Name", "", icall_RuntimeMethodInfo_get_Name },
    { "System.Reflection.RuntimeMethodInfo", "get_DeclaringType", "", icall_RuntimeMethodInfo_get_DeclaringType },
    { "System.Reflection.RuntimeMethodInfo", "get_Attributes", "", icall_RuntimeMethodInfo_get_Attributes },
    { "System.Reflection.RuntimeMethodInfo", "get_ReturnType", "", icall_RuntimeMethodInfo_get_ReturnType },
    { "System.Reflection.RuntimeMethodInfo", "get_ContainsGenericParameters", "", icall_RuntimeMethodInfo_get_ContainsGenericParameters },
    { "System.Reflection.RuntimeMethodInfo", "get_IsGenericMethod", "", icall_RuntimeMethodInfo_get_IsGenericMethod },
    { "System.Reflection.RuntimeMethodInfo", "get_IsGenericMethodDefinition", "", icall_RuntimeMethodInfo_get_IsGenericMethodDefinition },
    { "System.Reflection.RuntimeMethodInfo", "GetGenericArguments", "", icall_RuntimeMethodInfo_GetGenericArguments },
    { "System.Reflection.RuntimeMethodInfo", "GetGenericMethodDefinition", "", icall_RuntimeMethodInfo_GetGenericMethodDefinition },
    { "System.Reflection.RuntimeMethodInfo", "MakeGenericMethod", "System.Type[]", icall_RuntimeMethodInfo_MakeGenericMethod },
    { "System.Reflection.RuntimeMethodInfo", "GetParameters", "", icall_RuntimeMethodInfo_GetParameters },
    { "System.Reflection.RuntimeMethodInfo", "InvokeCore", "System.Object,System.Object[]", icall_RuntimeMethodInfo_Invoke },
    { "System.Reflection.RuntimeConstructorInfo", "get_Name", "", icall_RuntimeMethodInfo_get_Name },
    { "System.Reflection.RuntimeConstructorInfo", "get_DeclaringType", "", icall_RuntimeMethodInfo_get_DeclaringType },
    { "System.Reflection.RuntimeConstructorInfo", "get_Attributes", "", icall_RuntimeMethodInfo_get_Attributes },
    { "System.Reflection.RuntimeConstructorInfo", "get_ContainsGenericParameters", "", icall_RuntimeMethodInfo_get_ContainsGenericParameters },
    { "System.Reflection.RuntimeConstructorInfo", "GetParameters", "", icall_RuntimeMethodInfo_GetParameters },
    { "System.Reflection.RuntimeConstructorInfo", "InvokeCore", "System.Object,System.Object[]", icall_RuntimeMethodInfo_Invoke },
    { "System.Reflection.RuntimeFieldInfo", "get_Name", "", icall_RuntimeFieldInfo_get_Name },
    { "System.Reflection.RuntimeFieldInfo", "get_DeclaringType", "", icall_RuntimeFieldInfo_get_DeclaringType },
    { "System.Reflection.RuntimeFieldInfo", "get_FieldType", "", icall_RuntimeFieldInfo_get_FieldType },
    { "System.Reflection.RuntimeFieldInfo", "get_Attributes", "", icall_RuntimeFieldInfo_get_Attributes },
    { "System.Reflection.RuntimeFieldInfo", "GetValue", "System.Object", icall_RuntimeFieldInfo_GetValue },
    { "System.Reflection.RuntimeFieldInfo", "SetValue", "System.Object,System.Object", icall_RuntimeFieldInfo_SetValue },
    { "System.Reflection.RuntimeParameterInfo", "get_Name", "", icall_RuntimeParameterInfo_get_Name },
    { "System.Reflection.RuntimeParameterInfo", "get_ParameterType", "", icall_RuntimeParameterInfo_get_ParameterType },
    { "System.Reflection.RuntimeParameterInfo", "get_Position", "", icall_RuntimeParameterInfo_get_Position },
    { "System.Reflection.RuntimeParameterInfo", "get_IsOptional", "", icall_RuntimeParameterInfo_get_IsOptional },
    { "System.Reflection.RuntimeParameterInfo", "get_DefaultValue", "", icall_RuntimeParameterInfo_get_DefaultValue },
    { "System.Reflection.RuntimePropertyInfo", "get_Name", "", icall_RuntimePropertyInfo_get_Name },
    { "System.Reflection.RuntimePropertyInfo", "get_DeclaringType", "", icall_RuntimePropertyInfo_get_DeclaringType },
    { "System.Reflection.RuntimePropertyInfo", "get_PropertyType", "", icall_RuntimePropertyInfo_get_PropertyType },
    { "System.Reflection.RuntimePropertyInfo", "get_CanRead", "", icall_RuntimePropertyInfo_get_CanRead },
    { "System.Reflection.RuntimePropertyInfo", "get_CanWrite", "", icall_RuntimePropertyInfo_get_CanWrite },
    { "System.Reflection.RuntimePropertyInfo", "GetGetMethod", "", icall_RuntimePropertyInfo_GetGetMethod },
    { "System.Reflection.RuntimePropertyInfo", "GetSetMethod", "", icall_RuntimePropertyInfo_GetSetMethod },
    { "System.Reflection.RuntimePropertyInfo", "GetIndexParameters", "", icall_RuntimePropertyInfo_GetIndexParameters },
    { "System.Reflection.RuntimeEventInfo", "get_Name", "", icall_RuntimeEventInfo_get_Name },
    { "System.Reflection.RuntimeEventInfo", "get_DeclaringType", "", icall_RuntimeEventInfo_get_DeclaringType },
    { "System.Reflection.RuntimeEventInfo", "get_Attributes", "", icall_RuntimeEventInfo_get_Attributes },
    { "System.Reflection.RuntimeEventInfo", "get_EventHandlerType", "", icall_RuntimeEventInfo_get_EventHandlerType },
    { "System.Reflection.RuntimeEventInfo", "GetAddMethod", "", icall_RuntimeEventInfo_GetAddMethod },
    { "System.Reflection.RuntimeEventInfo", "GetRemoveMethod", "", icall_RuntimeEventInfo_GetRemoveMethod },
    { "System.Reflection.RuntimeEventInfo", "GetRaiseMethod", "", icall_RuntimeEventInfo_GetRaiseMethod },
    
    /* System.ConsolePal */
    { "System.ConsolePal", "WriteString", "System.Int32,System.String", icall_ConsolePal_WriteString },
    { "System.ConsolePal", "WriteBytes", "System.Int32,System.Byte[],System.Int32,System.Int32", icall_ConsolePal_WriteBytes },
    { "System.ConsolePal", "ReadBytes", "System.Byte[],System.Int32", icall_ConsolePal_ReadBytes },

    /* System.Math */
    { "System.Math", "Abs", "System.Double", icall_Math_Abs_Double },
    { "System.Math", "Sin", "System.Double", icall_Math_Sin },
    { "System.Math", "Cos", "System.Double", icall_Math_Cos },
    { "System.Math", "Tan", "System.Double", icall_Math_Tan },
    { "System.Math", "Sqrt", "System.Double", icall_Math_Sqrt },
    { "System.Math", "Pow", "System.Double,System.Double", icall_Math_Pow },
    { "System.Math", "Log", "System.Double", icall_Math_Log },
    { "System.Math", "Log10", "System.Double", icall_Math_Log10 },
    { "System.Math", "Exp", "System.Double", icall_Math_Exp },
    { "System.Math", "Floor", "System.Double", icall_Math_Floor },
    { "System.Math", "Ceiling", "System.Double", icall_Math_Ceiling },
    { "System.Math", "Round", "System.Double", icall_Math_Round },
    { "System.Math", "Asin", "System.Double", icall_Math_Asin },
    { "System.Math", "Acos", "System.Double", icall_Math_Acos },
    { "System.Math", "Atan", "System.Double", icall_Math_Atan },
    { "System.Math", "Atan2", "System.Double,System.Double", icall_Math_Atan2 },
    { "System.Math", "Sinh", "System.Double", icall_Math_Sinh },
    { "System.Math", "Cosh", "System.Double", icall_Math_Cosh },
    { "System.Math", "Tanh", "System.Double", icall_Math_Tanh },
    { "System.Math", "Truncate", "System.Double", icall_Math_Truncate },
    
    /* System.Environment */
    { "System.Environment", "get_TickCount", "", icall_Environment_get_TickCount },
    { "System.Environment", "get_CurrentDirectory", "", icall_Environment_get_CurrentDirectory },
    { "System.Environment", "GetUtcNowTicks", "", icall_Environment_GetUtcNowTicks },
    { "System.DateTime", "GetLocalUtcOffsetCore", "System.Int64", icall_DateTime_GetLocalUtcOffsetCore },
    { "System.BitConverter", "IsLittleEndianCore", "", icall_BitConverter_IsLittleEndianCore },
    { "System.Environment", "Exit", "System.Int32", icall_Environment_Exit },
    { "System.Environment", "FailFastCore", "System.String", icall_Environment_FailFastCore },
    { "System.Diagnostics.DebugProvider", "WriteCore", "System.String", icall_DebugProvider_WriteCore },
    { "System.Diagnostics.Stopwatch", "GetTimestamp", "", icall_Stopwatch_GetTimestamp },
    
    /* System.Array */
    { "System.Array", "get_Length", "", icall_Array_get_Length },
    { "System.Array", "get_Rank", "", icall_Array_get_Rank },
    { "System.Array", "GetLength", "System.Int32", icall_Array_GetLength },
    { "System.Array", "GetLowerBound", "System.Int32", icall_Array_GetLowerBound },
    { "System.Array", "GetUpperBound", "System.Int32", icall_Array_GetUpperBound },
    { "System.Array", "CanPrimitiveWiden", "System.Type,System.Type", icall_Array_CanPrimitiveWiden },
    { "System.Array", "CopyCore", "System.Array,System.Int32,System.Array,System.Int32,System.Int32", icall_Array_Copy },
    { "System.Array", "Clear", "System.Array,System.Int32,System.Int32", icall_Array_Clear },
    { "System.Array", "GetValue", "System.Int32", icall_Array_GetValue },
    { "System.Array", "GetValue", "System.Int32,System.Int32", icall_Array_GetValue },
    { "System.Array", "GetValue", "System.Int32,System.Int32,System.Int32", icall_Array_GetValue },
    { "System.Array", "GetValue", "System.Int32[]", icall_Array_GetValue },
    { "System.Array", "SetValue", "System.Object,System.Int32", icall_Array_SetValue },
    { "System.Array", "SetValue", "System.Object,System.Int32,System.Int32", icall_Array_SetValue },
    { "System.Array", "SetValue", "System.Object,System.Int32,System.Int32,System.Int32", icall_Array_SetValue },
    { "System.Array", "SetValue", "System.Object,System.Int32[]", icall_Array_SetValue },
    { "System.Array", "CreateInstanceCore", "System.Type,System.Int32[],System.Int32[]", icall_Array_CreateInstanceCore },

    /* System.GC */
    { "System.GC", "Collect", "", icall_GC_Collect },
    { "System.GC", "GetTotalMemory", "System.Boolean", icall_GC_GetTotalMemory },
    { "System.GC", "SuppressFinalizeInternal", "System.Object", icall_GC_SuppressFinalize },
    { "System.GC", "ReRegisterForFinalizeInternal", "System.Object", icall_GC_ReRegisterForFinalize },
    { "System.GC", "WaitForPendingFinalizers", "", icall_GC_WaitForPendingFinalizers },

    /* System.Type */
    { "System.Type", "GetTypeFromHandle", "System.RuntimeTypeHandle", icall_Type_GetTypeFromHandle },
    { "System.Type", "TypeHandleCore", "", icall_Type_TypeHandleCore },
    { "System.Type", "NameCore", "", icall_Type_NameCore },
    { "System.Type", "NamespaceCore", "", icall_Type_NamespaceCore },
    { "System.Type", "ToStringCore", "", icall_Type_ToStringCore },
    { "System.Type", "get_BaseType", "", icall_Type_get_BaseType },
    { "System.Type", "get_DeclaringType", "", icall_Type_get_DeclaringType },
    { "System.Type", "get_Attributes", "", icall_Type_get_Attributes },
    { "System.Type", "get_IsClass", "", icall_Type_get_IsClass },
    { "System.Type", "get_IsValueType", "", icall_Type_get_IsValueType },
    { "System.Type", "get_IsInterface", "", icall_Type_get_IsInterface },
    { "System.Type", "get_IsArray", "", icall_Type_get_IsArray },
    { "System.Type", "get_IsEnum", "", icall_Type_get_IsEnum },
    { "System.Type", "GetEnumUnderlyingTypeCore", "", icall_Type_GetEnumUnderlyingTypeCore },
    { "System.Type", "get_HasElementType", "", icall_Type_get_HasElementType },
    { "System.Type", "get_IsPointer", "", icall_Type_get_IsPointer },
    { "System.Type", "get_IsByRef", "", icall_Type_get_IsByRef },
    { "System.Type", "get_IsGenericType", "", icall_Type_get_IsGenericType },
    { "System.Type", "get_IsGenericTypeDefinition", "", icall_Type_get_IsGenericTypeDefinition },
    { "System.Type", "get_IsGenericParameter", "", icall_Type_get_IsGenericParameter },
    { "System.Type", "get_ContainsGenericParameters", "", icall_Type_get_ContainsGenericParameters },
    { "System.Type", "get_GenericParameterPosition", "", icall_Type_get_GenericParameterPosition },
    { "System.Type", "get_GenericParameterAttributes", "", icall_Type_get_GenericParameterAttributes },
    { "System.Type", "get_DeclaringMethod", "", icall_Type_get_DeclaringMethod },
    { "System.Type", "GetElementType", "", icall_Type_GetElementType },
    { "System.Type", "GetArrayRank", "", icall_Type_GetArrayRank },
    { "System.Type", "GetGenericArguments", "", icall_Type_GetGenericArguments },
    { "System.Type", "GetGenericParameterConstraints", "", icall_Type_GetGenericParameterConstraints },
    { "System.Type", "GetGenericTypeDefinitionCore", "", icall_Type_GetGenericTypeDefinitionCore },
    { "System.Type", "GetInterfaces", "", icall_Type_GetInterfaces },
    { "System.Type", "MakeGenericType", "System.Type[]", icall_Type_MakeGenericType },
    { "System.Type", "MakeSZArrayTypeCore", "", icall_Type_MakeSZArrayTypeCore },
    { "System.Type", "MakeArrayTypeCore", "System.Int32", icall_Type_MakeArrayTypeCore },
    { "System.Type", "IsSZArrayCore", "", icall_Type_IsSZArrayCore },
    { "System.Type", "MakePointerTypeCore", "", icall_Type_MakePointerTypeCore },
    { "System.Type", "MakeByRefTypeCore", "", icall_Type_MakeByRefTypeCore },

    /* System.Enum */
    { "System.Enum", "GetEnumRawValues", "System.Type", icall_Enum_GetEnumRawValues },
    { "System.Enum", "GetEnumRawNames", "System.Type", icall_Enum_GetEnumRawNames },
    { "System.Enum", "HasFlagsAttributeCore", "System.Type", icall_Enum_HasFlagsAttributeCore },
    { "System.Enum", "GetRawValue", "", icall_Enum_GetRawValue },
    { "System.Enum", "InternalBoxEnum", "System.Type,System.Int64", icall_Enum_InternalBoxEnum },

    /* System.Runtime.CompilerServices.RuntimeHelpers */
    { "System.Runtime.CompilerServices.RuntimeHelpers", "InitializeArray", "System.Array,System.RuntimeFieldHandle", icall_RuntimeHelpers_InitializeArray },
    { "System.Runtime.CompilerServices.RuntimeHelpers", "RunClassConstructorCore", "System.Type", icall_RuntimeHelpers_RunClassConstructorCore },
    { "System.Runtime.CompilerServices.RuntimeHelpers", "TryEnsureSufficientExecutionStack", "", icall_RuntimeHelpers_TryEnsureSufficientExecutionStack },

    /* System.Threading.Interlocked */
    { "System.Threading.Interlocked", "Increment", "System.Int32&", icall_Interlocked_Increment_Int32 },
    { "System.Threading.Interlocked", "Increment", "System.Int64&", icall_Interlocked_Increment_Int64 },
    { "System.Threading.Interlocked", "Decrement", "System.Int32&", icall_Interlocked_Decrement_Int32 },
    { "System.Threading.Interlocked", "Decrement", "System.Int64&", icall_Interlocked_Decrement_Int64 },
    { "System.Threading.Interlocked", "Exchange", "System.Int32&,System.Int32", icall_Interlocked_Exchange_Int32 },
    { "System.Threading.Interlocked", "Exchange", "System.Int64&,System.Int64", icall_Interlocked_Exchange_Int64 },
    { "System.Threading.Interlocked", "Exchange", "System.Object&,System.Object", icall_Interlocked_Exchange_Object },
    { "System.Threading.Interlocked", "CompareExchange", "System.Int32&,System.Int32,System.Int32", icall_Interlocked_CompareExchange_Int32 },
    { "System.Threading.Interlocked", "CompareExchange", "System.Int64&,System.Int64,System.Int64", icall_Interlocked_CompareExchange_Int64 },
    { "System.Threading.Interlocked", "CompareExchange", "System.Object&,System.Object,System.Object", icall_Interlocked_CompareExchange_Object },
    { "System.Threading.Interlocked", "CompareExchange", "!!0&,!!0,!!0", icall_Interlocked_CompareExchange_Object },
    { "System.Threading.Interlocked", "Exchange", "!!0&,!!0", icall_Interlocked_Exchange_Object },
    { "System.Threading.Interlocked", "Add", "System.Int32&,System.Int32", icall_Interlocked_Add_Int32 },
    { "System.Threading.Interlocked", "Add", "System.Int64&,System.Int64", icall_Interlocked_Add_Int64 },
    { "System.Threading.Interlocked", "MemoryBarrier", "", icall_Interlocked_MemoryBarrier },

    /* System.Threading.Thread */
    { "System.Threading.Thread", "Sleep", "System.Int32", icall_Thread_Sleep },
    { "System.Threading.Thread", "StartInternal", "System.Delegate,System.Boolean,System.Int32", icall_Thread_StartInternal },
    { "System.Threading.Thread", "GetIsBackgroundCore", "", icall_Thread_GetIsBackgroundCore },
    { "System.Threading.Thread", "SetIsBackgroundCore", "System.Boolean", icall_Thread_SetIsBackgroundCore },
    { "System.Threading.Thread", "GetIsAliveInternal", "", icall_Thread_GetIsAliveInternal },
    { "System.Threading.Thread", "JoinInternal", "System.Int32", icall_Thread_JoinInternal },
    { "System.Threading.Thread", "GetCurrentThreadInternal", "", icall_Thread_GetCurrentThreadInternal },

    /* System.Threading.Monitor */
    { "System.Threading.Monitor", "Enter", "System.Object", icall_Monitor_Enter },
    { "System.Threading.Monitor", "Exit", "System.Object", icall_Monitor_Exit },
    { "System.Threading.Monitor", "TryEnter", "System.Object,System.Int32", icall_Monitor_TryEnter },
    { "System.Threading.Monitor", "IsEnteredCore", "System.Object", icall_Monitor_IsEnteredCore },
    { "System.Threading.Monitor", "Wait", "System.Object,System.Int32", icall_Monitor_Wait },
    { "System.Threading.Monitor", "Pulse", "System.Object", icall_Monitor_Pulse },
    { "System.Threading.Monitor", "PulseAll", "System.Object", icall_Monitor_PulseAll },

    /* System.Runtime.InteropServices.Marshal */
    { "System.Runtime.InteropServices.Marshal", "SizeOfCore", "System.Type", icall_Marshal_SizeOfCore },
    { "System.Runtime.InteropServices.Marshal", "AllocHGlobalCore", "System.Int32", icall_Marshal_AllocHGlobalCore },
    { "System.Runtime.InteropServices.Marshal", "FreeHGlobal", "System.IntPtr", icall_Marshal_FreeHGlobal },
    { "System.Runtime.InteropServices.Marshal", "CopyToNative", "System.Byte[],System.Int32,System.IntPtr,System.Int32", icall_Marshal_CopyToNative },
    { "System.Runtime.InteropServices.Marshal", "CopyFromNative", "System.IntPtr,System.Byte[],System.Int32,System.Int32", icall_Marshal_CopyFromNative },
    { "System.Runtime.InteropServices.Marshal", "PtrToStringAnsiCore", "System.IntPtr", icall_Marshal_PtrToStringAnsiCore },
    { "System.Runtime.InteropServices.Marshal", "PtrToStringUniCore", "System.IntPtr", icall_Marshal_PtrToStringUniCore },
    { "System.Runtime.InteropServices.Marshal", "StringToHGlobalAnsiCore", "System.String", icall_Marshal_StringToHGlobalAnsiCore },
    { "System.Runtime.InteropServices.Marshal", "StringToHGlobalUniCore", "System.String", icall_Marshal_StringToHGlobalUniCore },
    { "System.Runtime.InteropServices.Marshal", "GetLastWin32Error", "", icall_Marshal_GetLastWin32Error },
    { "System.Runtime.InteropServices.Marshal", "ContainsReferencesCore", "System.Object", icall_Marshal_ContainsReferencesCore },
    { "System.Runtime.InteropServices.GCHandle", "InternalAlloc", "System.Object,System.Runtime.InteropServices.GCHandleType", icall_GCHandle_InternalAlloc },
    { "System.Runtime.InteropServices.GCHandle", "InternalFree", "System.IntPtr", icall_GCHandle_InternalFree },
    { "System.Runtime.InteropServices.GCHandle", "InternalGet", "System.IntPtr", icall_GCHandle_InternalGet },
    { "System.Runtime.InteropServices.GCHandle", "InternalSet", "System.IntPtr,System.Object", icall_GCHandle_InternalSet },
    { "System.Runtime.InteropServices.GCHandle", "InternalGetHandleType", "System.IntPtr", icall_GCHandle_InternalGetHandleType },
    { "System.Runtime.InteropServices.GCHandle", "InternalAddrOfPinnedObject", "System.IntPtr", icall_GCHandle_InternalAddrOfPinnedObject },

    /* Sentinel */
    { NULL, NULL, NULL, NULL }
};

/* ============================================================================
 * Registration Function
 * ============================================================================ */

iron_result_t iron_register_corlib(iron_exec_context_t *ctx)
{
    const icall_entry_t *entry;
    iron_result_t result;
    
    if (!ctx) return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "ctx is NULL");
    
    for (entry = g_icall_table; entry->type_name != NULL; entry++) {
        result = iron_register_internal_call(ctx, entry->type_name, entry->method_name, entry->signature, entry->fn);
        if (!IRON_RESULT_OK(result)) {
            return result;
        }
    }
    
    return IRON_SUCCESS;
}

iron_u32 iron_corlib_verify_internal_calls(iron_exec_context_t *ctx, iron_assembly_t *corlib)
{
    const icall_entry_t *entry;
    char *method_keys;
    iron_u32 method_key_count;
    iron_u32 row_count;
    iron_u32 row;
    iron_u32 problems;
    iron_size keys_size;

    if (!ctx || !corlib) {
        return 1;
    }

    row_count = corlib->metadata.tables[IRON_TABLE_METHOD_DEF].row_count;
    if (!iron_size_mul_add(row_count, IRON_INTERNAL_CALL_KEY_SIZE, 0, &keys_size)) {
        return 1;
    }
    method_keys = (char *)iron_alloc(ctx->allocator, keys_size == 0 ? 1 : keys_size);
    if (!method_keys) {
        return 1;
    }

    problems = 0;
    method_key_count = 0;
    for (row = 1; row <= row_count; row++) {
        iron_runtime_method_t *method;
        char *key;

        method = iron_resolve_method_token(corlib, IRON_MAKE_TOKEN(IRON_TABLE_METHOD_DEF, row));
        if (!method || !method->is_internal_call) {
            continue;
        }
        key = method_keys + (iron_size)method_key_count * IRON_INTERNAL_CALL_KEY_SIZE;
        if (!iron_internal_call_key(method, key, IRON_INTERNAL_CALL_KEY_SIZE)) {
            fprintf(stderr, "InternalCall method with an undecodable signature: %s\n", method->name ? method->name : "?");
            problems++;
            continue;
        }
        method_key_count++;
        if (!iron_lookup_internal_call(ctx, method)) {
            fprintf(stderr, "InternalCall method without a native implementation: %s\n", key);
            problems++;
        }
    }

    for (entry = g_icall_table; entry->type_name != NULL; entry++) {
        char key[IRON_INTERNAL_CALL_KEY_SIZE];
        iron_u32 index;
        iron_bool found;

        snprintf(key, sizeof(key), "%s::%s(%s)", entry->type_name, entry->method_name, entry->signature ? entry->signature : "");
        found = IRON_FALSE;
        for (index = 0; index < method_key_count && !found; index++) {
            found = strcmp(key, method_keys + (iron_size)index * IRON_INTERNAL_CALL_KEY_SIZE) == 0;
        }
        if (!found) {
            fprintf(stderr, "Native internal call without an InternalCall method: %s\n", key);
            problems++;
        }
    }

    iron_free(ctx->allocator, method_keys, keys_size == 0 ? 1 : keys_size);
    return problems;
}

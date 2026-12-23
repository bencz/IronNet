using System.Runtime.CompilerServices;

namespace System.Reflection
{
    internal sealed class RuntimePropertyInfo : PropertyInfo
    {
        // .NET's RuntimePropertyInfo.ToString: "Int32 Number", "System.String Item [Int32]".
        public override string ToString()
        {
            string text = PropertyType.FormatTypeName() + " " + Name;
            ParameterInfo[] parameters = GetIndexParameters();
            if (parameters.Length > 0)
            {
                text += " [";
                for (int i = 0; i < parameters.Length; i++)
                {
                    Type parameterType = parameters[i].ParameterType;
                    string typeName = parameterType.FormatTypeName();
                    text += (i == 0 ? "" : ", ") + (parameterType.IsByRef ? typeName.TrimEnd('&') + " ByRef" : typeName);
                }
                text += "]";
            }
            return text;
        }

        internal RuntimePropertyInfo(IntPtr handle)
        {
            SetHandle(handle);
        }

        public override extern string Name { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern Type DeclaringType { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern Type PropertyType { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern bool CanRead { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public override extern bool CanWrite { [MethodImpl(MethodImplOptions.InternalCall)] get; }

        public override object GetValue(object obj, object[] index)
        {
            MethodInfo getter = GetGetMethod();
            if (getter == null)
            {
                throw new InvalidOperationException("Property does not have a getter.");
            }

            return getter.Invoke(obj, index);
        }

        public override void SetValue(object obj, object value, object[] index)
        {
            MethodInfo setter = GetSetMethod();
            if (setter == null)
            {
                throw new InvalidOperationException("Property does not have a setter.");
            }

            int indexCount = index == null ? 0 : index.Length;
            object[] parameters = new object[indexCount + 1];
            for (int parameterIndex = 0; parameterIndex < indexCount; parameterIndex++)
            {
                parameters[parameterIndex] = index[parameterIndex];
            }
            parameters[indexCount] = value;
            setter.Invoke(obj, parameters);
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public override extern MethodInfo GetGetMethod();

        [MethodImpl(MethodImplOptions.InternalCall)]
        public override extern MethodInfo GetSetMethod();

        [MethodImpl(MethodImplOptions.InternalCall)]
        public override extern ParameterInfo[] GetIndexParameters();
    }
}

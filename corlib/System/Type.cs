using System.Runtime.CompilerServices;
using System.Text;
using System.Reflection;

namespace System
{
    /// <summary>
    /// Represents type declarations: class types, interface types, array types, value types, enumeration types
    /// </summary>
    public abstract class Type
    {
        // The members the lookups without BindingFlags return, as in .NET: public, instance and static, declared or
        // inherited (inherited static members only with FlattenHierarchy).
        private const BindingFlags DefaultLookup = BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public;

        // The names follow .NET's RuntimeType: Name is the last segment (List`1, Enumerator, Int32[]), FullName adds the
        // namespace and enclosing types and, for a constructed generic type, the assembly-qualified arguments (null when
        // the type contains generic parameters), ToString writes the arguments by full name, Namespace is that of the
        // outermost type (null for the global namespace).
        public string Name
        {
            get
            {
                if (HasElementType)
                {
                    return GetElementType().Name + ElementSuffix();
                }
                if (IsGenericType && !IsGenericTypeDefinition)
                {
                    return GetGenericTypeDefinition().Name;
                }
                return NameCore();
            }
        }

        public string FullName
        {
            get
            {
                // Names that cannot be parsed back are null; a generic type definition and the arrays, pointers and byrefs
                // over one keep theirs (RuntimeTypeCache.GetFullName).
                if (IsGenericParameter || (ContainsGenericParameters && !RootElementType().IsGenericTypeDefinition))
                {
                    return null;
                }
                if (HasElementType)
                {
                    string elementName = GetElementType().FullName;
                    return elementName == null ? null : elementName + ElementSuffix();
                }
                if (IsGenericType && !IsGenericTypeDefinition)
                {
                    Type[] arguments = GetGenericArguments();
                    StringBuilder builder = new StringBuilder(GetGenericTypeDefinition().FullName);
                    builder.Append('[');
                    for (int i = 0; i < arguments.Length; i++)
                    {
                        if (i != 0)
                        {
                            builder.Append(',');
                        }
                        builder.Append('[').Append(arguments[i].AssemblyQualifiedName).Append(']');
                    }
                    return builder.Append(']').ToString();
                }
                return ToStringCore();
            }
        }

        public string AssemblyQualifiedName
        {
            get
            {
                string fullName = FullName;
                return fullName == null ? null : fullName + ", " + Assembly.FullName;
            }
        }

        public string Namespace
        {
            get
            {
                if (HasElementType)
                {
                    return GetElementType().Namespace;
                }
                if (IsGenericType && !IsGenericTypeDefinition)
                {
                    return GetGenericTypeDefinition().Namespace;
                }
                Type declaring = DeclaringType;
                if (declaring != null)
                {
                    return declaring.Namespace;
                }
                string ns = NamespaceCore();
                return ns.Length == 0 ? null : ns;
            }
        }

        private Type RootElementType()
        {
            Type type = this;
            while (type.HasElementType)
            {
                type = type.GetElementType();
            }
            return type;
        }

        private string ElementSuffix()
        {
            if (IsArray)
            {
                return ArraySuffix(GetArrayRank(), IsSZArrayCore());
            }
            return IsPointer ? "*" : "&";
        }

        // The name suffix of an array: [] for a vector, [*] for a rank-1 multi-dimensional array, [,] and so on.
        private static string ArraySuffix(int rank, bool szArray)
        {
            if (szArray)
            {
                return "[]";
            }
            return rank == 1 ? "[*]" : "[" + new string(',', rank - 1) + "]";
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern bool IsSZArrayCore();

        // The type's own simple name from its metadata (TypeDef or generic parameter name).
        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern string NameCore();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern string NamespaceCore();

        // The Type.ToString form of the runtime's type name writer (iron_type_append_name).
        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern string ToStringCore();

        /// <summary>
        /// Gets the type from which the current Type directly inherits
        /// </summary>
        public extern Type BaseType { [MethodImpl(MethodImplOptions.InternalCall)] get; }

        public virtual Type GetEnumUnderlyingType()
        {
            Type underlying = GetEnumUnderlyingTypeCore();
            if (underlying == null)
            {
                throw new ArgumentException(SR.Arg_MustBeEnum, "enumType");
            }
            return underlying;
        }

        public virtual string GetEnumName(object value) => Enum.GetEnumName(this, value);

        public virtual string[] GetEnumNames() => Enum.GetEnumNames(this);

        public virtual Array GetEnumValues() => Enum.GetEnumValues(this);

        public virtual bool IsEnumDefined(object value) => Enum.IsEnumDefined(this, value);

        // The primitive type of an enum's value, null when this is not an enum.
        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern Type GetEnumUnderlyingTypeCore();

        // Whether c derives from this type through its base types (interfaces and the type itself do not count).
        public virtual bool IsSubclassOf(Type c)
        {
            ArgumentNullException.ThrowIfNull(c, "type");
            Type p = this;
            if (p == c)
            {
                return false;
            }

            while (p != null)
            {
                if (p == c)
                {
                    return true;
                }
                p = p.BaseType;
            }

            return false;
        }

        /// <summary>
        /// Gets the type that declares the current nested type
        /// </summary>
        public extern Type DeclaringType { [MethodImpl(MethodImplOptions.InternalCall)] get; }

        public extern TypeAttributes Attributes { [MethodImpl(MethodImplOptions.InternalCall)] get; }

        /// <summary>
        /// Gets the assembly in which the type is declared
        /// </summary>
        // The assembly that defines the type; an array, pointer or constructed generic type belongs to the assembly of its
        // element type or generic definition, as in .NET.
        public Assembly Assembly
        {
            get
            {
                if (HasElementType)
                {
                    return GetElementType().Assembly;
                }
                if (IsGenericType && !IsGenericTypeDefinition)
                {
                    return GetGenericTypeDefinition().Assembly;
                }
                return Assembly.GetAssemblyCore(this);
            }
        }

        /// <summary>
        /// Gets a value indicating whether the Type is a class
        /// </summary>
        public extern bool IsClass { [MethodImpl(MethodImplOptions.InternalCall)] get; }

        /// <summary>
        /// Gets a value indicating whether the Type is a value type
        /// </summary>
        public extern bool IsValueType { [MethodImpl(MethodImplOptions.InternalCall)] get; }

        /// <summary>
        /// Gets a value indicating whether the Type is an interface
        /// </summary>
        public extern bool IsInterface { [MethodImpl(MethodImplOptions.InternalCall)] get; }

        /// <summary>
        /// Gets a value indicating whether the Type is an array
        /// </summary>
        public extern bool IsArray { [MethodImpl(MethodImplOptions.InternalCall)] get; }

        /// <summary>
        /// Gets a value indicating whether the Type is an enumeration
        /// </summary>
        public extern bool IsEnum { [MethodImpl(MethodImplOptions.InternalCall)] get; }

        public extern bool HasElementType { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public extern bool IsPointer { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public extern bool IsByRef { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public extern bool IsGenericType { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public extern bool IsGenericTypeDefinition { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public extern bool IsGenericParameter { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public extern bool ContainsGenericParameters { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public extern int GenericParameterPosition { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public extern GenericParameterAttributes GenericParameterAttributes { [MethodImpl(MethodImplOptions.InternalCall)] get; }
        public extern MethodBase DeclaringMethod { [MethodImpl(MethodImplOptions.InternalCall)] get; }

        public bool IsAbstract => (Attributes & TypeAttributes.Abstract) != 0;
        public bool IsSealed => (Attributes & TypeAttributes.Sealed) != 0;
        public bool IsPublic => (Attributes & TypeAttributes.VisibilityMask) == TypeAttributes.Public;
        public bool IsNested => DeclaringType != null;

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern Type GetElementType();

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern int GetArrayRank();

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern Type[] GetGenericArguments();

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern Type[] GetGenericParameterConstraints();

        public Type GetGenericTypeDefinition()
        {
            if (!IsGenericType)
            {
                throw new InvalidOperationException("This operation is only valid on a generic type.");
            }

            return GetGenericTypeDefinitionCore();
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern Type GetGenericTypeDefinitionCore();

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern Type[] GetInterfaces();

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern Type MakeGenericType(params Type[] typeArguments);

        public Type MakeArrayType()
        {
            ThrowIfInvalidArrayElement("[]");
            return MakeSZArrayTypeCore();
        }

        public Type MakeArrayType(int rank)
        {
            if (rank <= 0)
            {
                throw new IndexOutOfRangeException();
            }
            string suffix = ArraySuffix(rank, false);
            ThrowIfInvalidArrayElement(suffix);
            if (rank > MaxArrayRank)
            {
                throw new TypeLoadException(SR.Format(SR.ClassLoad_RankTooLarge, ToString() + suffix, Assembly.FullName));
            }
            return MakeArrayTypeCore(rank);
        }

        public Type MakePointerType()
        {
            if (IsByRef)
            {
                throw new TypeLoadException(SR.Format(TypeLoad_PointerToByRef, ToString(), Assembly.FullName));
            }
            return MakePointerTypeCore();
        }

        public Type MakeByRefType()
        {
            if (IsByRef)
            {
                throw new TypeLoadException(SR.Format(TypeLoad_ByRefOfByRef, ToString(), Assembly.FullName));
            }
            return MakeByRefTypeCore();
        }

        // The type loader's limit on the rank of an array (IRON_ARRAY_MAX_RANK; ECMA-335 states none, .NET loads 32).
        private const int MaxArrayRank = 32;

        // The messages of the CoreCLR type loader (mscorrc.rc), which have no managed resource.
        private const string TypeLoad_ByRefOfByRef = "Could not create a ByRef of a ByRef. Type: '{0}'. Assembly: '{1}'.";
        private const string TypeLoad_PointerToByRef = "Could not create a pointer to a ByRef. Type: '{0}'. Assembly: '{1}'.";
        private const string TypeLoad_ArrayOfByRef = "Could not create array type '{0}' from assembly '{1}' because the element type is ByRef.";
        private const string TypeLoad_ArrayOfVoid = "Could not create array type '{0}' from assembly '{1}' because the element type is System.Void.";

        // An array element cannot be a byref or System.Void (II.14.1 and the loader's checks); suffix is the array part
        // of the name the message gives for System.Void.
        private void ThrowIfInvalidArrayElement(string suffix)
        {
            if (IsByRef)
            {
                throw new TypeLoadException(SR.Format(TypeLoad_ArrayOfByRef, ToString(), Assembly.FullName));
            }
            if (this == typeof(void))
            {
                throw new TypeLoadException(SR.Format(TypeLoad_ArrayOfVoid, ToString() + suffix, Assembly.FullName));
            }
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern Type MakeSZArrayTypeCore();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern Type MakeArrayTypeCore(int rank);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern Type MakePointerTypeCore();

        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern Type MakeByRefTypeCore();

        public MethodInfo[] GetMethods()
        {
            return GetMethods(DefaultLookup);
        }

        public MethodInfo[] GetMethods(BindingFlags bindingAttr)
        {
            return GetMethodsCore(bindingAttr);
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern MethodInfo[] GetMethodsCore(BindingFlags bindingAttr);

        public MethodInfo GetMethod(string name)
        {
            return GetMethod(name, DefaultLookup);
        }

        public MethodInfo GetMethod(string name, BindingFlags bindingAttr)
        {
            if (name == null)
            {
                throw new ArgumentNullException("name");
            }

            MethodInfo match = null;
            MethodInfo[] methods = GetMethods(bindingAttr);
            bool ignoreCase = (bindingAttr & BindingFlags.IgnoreCase) != 0;
            for (int index = 0; index < methods.Length; index++)
            {
                if (!NamesEqual(methods[index].Name, name, ignoreCase))
                {
                    continue;
                }
                if (match == null)
                {
                    // The methods come most derived first: of several with one signature, the first is returned, as
                    // .NET's DefaultBinder.FindMostDerivedNewSlotMeth does.
                    match = methods[index];
                }
                else if (!SameParameterTypes(match, methods[index]))
                {
                    throw new AmbiguousMatchException(SR.Format(SR.Arg_AmbiguousMatchException_MemberInfo, match.DeclaringType, match));
                }
            }

            return match;
        }

        public MethodInfo GetMethod(string name, Type[] types)
        {
            return GetMethod(name, DefaultLookup, types);
        }

        internal static bool SameParameterTypes(MethodBase left, MethodBase right)
        {
            ParameterInfo[] leftParameters = left.GetParameters();
            ParameterInfo[] rightParameters = right.GetParameters();
            if (leftParameters.Length != rightParameters.Length)
            {
                return false;
            }
            for (int i = 0; i < leftParameters.Length; i++)
            {
                if (leftParameters[i].ParameterType != rightParameters[i].ParameterType)
                {
                    return false;
                }
            }
            return true;
        }

        public MethodInfo GetMethod(string name, BindingFlags bindingAttr, Type[] types)
        {
            if (name == null)
            {
                throw new ArgumentNullException("name");
            }
            if (types == null)
            {
                throw new ArgumentNullException("types");
            }

            MethodInfo[] methods = GetMethods(bindingAttr);
            bool ignoreCase = (bindingAttr & BindingFlags.IgnoreCase) != 0;
            for (int methodIndex = 0; methodIndex < methods.Length; methodIndex++)
            {
                MethodInfo method = methods[methodIndex];
                if (!NamesEqual(method.Name, name, ignoreCase))
                {
                    continue;
                }

                ParameterInfo[] parameters = method.GetParameters();
                if (parameters.Length != types.Length)
                {
                    continue;
                }

                bool matches = true;
                for (int parameterIndex = 0; parameterIndex < parameters.Length; parameterIndex++)
                {
                    if (types[parameterIndex] == null)
                    {
                        throw new ArgumentNullException("types");
                    }
                    if (parameters[parameterIndex].ParameterType != types[parameterIndex])
                    {
                        matches = false;
                        break;
                    }
                }
                if (matches)
                {
                    return method;
                }
            }

            return null;
        }

        public ConstructorInfo TypeInitializer
        {
            get
            {
                ConstructorInfo[] constructors = GetConstructors(BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic);
                return constructors.Length == 0 ? null : constructors[0];
            }
        }

        public ConstructorInfo[] GetConstructors()
        {
            return GetConstructors(BindingFlags.Public | BindingFlags.Instance);
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern ConstructorInfo[] GetConstructors(BindingFlags bindingAttr);

        public ConstructorInfo GetConstructor(Type[] types)
        {
            if (types == null)
            {
                throw new ArgumentNullException("types");
            }

            ConstructorInfo[] constructors = GetConstructors();
            for (int constructorIndex = 0; constructorIndex < constructors.Length; constructorIndex++)
            {
                ParameterInfo[] parameters = constructors[constructorIndex].GetParameters();
                if (parameters.Length != types.Length)
                {
                    continue;
                }

                bool matches = true;
                for (int parameterIndex = 0; parameterIndex < parameters.Length; parameterIndex++)
                {
                    if (types[parameterIndex] == null)
                    {
                        throw new ArgumentNullException("types");
                    }
                    if (parameters[parameterIndex].ParameterType != types[parameterIndex])
                    {
                        matches = false;
                        break;
                    }
                }
                if (matches)
                {
                    return constructors[constructorIndex];
                }
            }

            return null;
        }

        public FieldInfo[] GetFields()
        {
            return GetFields(DefaultLookup);
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern FieldInfo[] GetFields(BindingFlags bindingAttr);

        public FieldInfo GetField(string name)
        {
            return GetField(name, DefaultLookup);
        }

        public FieldInfo GetField(string name, BindingFlags bindingAttr)
        {
            if (name == null)
            {
                throw new ArgumentNullException("name");
            }

            FieldInfo[] fields = GetFields(bindingAttr);
            bool ignoreCase = (bindingAttr & BindingFlags.IgnoreCase) != 0;
            for (int index = 0; index < fields.Length; index++)
            {
                if (NamesEqual(fields[index].Name, name, ignoreCase))
                {
                    return fields[index];
                }
            }

            return null;
        }

        public PropertyInfo[] GetProperties()
        {
            return GetProperties(DefaultLookup);
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern PropertyInfo[] GetProperties(BindingFlags bindingAttr);

        public PropertyInfo GetProperty(string name)
        {
            return GetProperty(name, DefaultLookup);
        }

        public static readonly Type[] EmptyTypes = Array.Empty<Type>();

        private static readonly Type[] s_primitiveTypes =
        {
            typeof(bool), typeof(char), typeof(sbyte), typeof(byte), typeof(short), typeof(ushort), typeof(int), typeof(uint),
            typeof(long), typeof(ulong), typeof(float), typeof(double), typeof(IntPtr), typeof(UIntPtr),
        };

        public bool IsPrimitive => Array.IndexOf(s_primitiveTypes, this) >= 0;

        // How reflection's ToString methods name a type: by its simple name when its innermost element type is a
        // primitive, nested or void, else by its full ToString form (.NET's Type.FormatTypeName).
        internal string FormatTypeName()
        {
            Type elementType = this;
            while (elementType.HasElementType)
            {
                elementType = elementType.GetElementType();
            }

            if (elementType.IsPrimitive || elementType.IsNested || elementType == typeof(void))
            {
                return Name;
            }

            return ToString();
        }

        public PropertyInfo GetProperty(string name, Type returnType) => GetPropertyCore(name, returnType, null);

        public PropertyInfo GetProperty(string name, Type[] types)
        {
            ArgumentNullException.ThrowIfNull(types);
            return GetPropertyCore(name, null, types);
        }

        public PropertyInfo GetProperty(string name, Type returnType, Type[] types)
        {
            ArgumentNullException.ThrowIfNull(types);
            return GetPropertyCore(name, returnType, types);
        }

        // The public property named name whose index parameter types are exactly types (when given) and whose type is
        // returnType (when given).
        private PropertyInfo GetPropertyCore(string name, Type returnType, Type[] types)
        {
            ArgumentNullException.ThrowIfNull(name);
            if (types != null)
            {
                for (int i = 0; i < types.Length; i++)
                {
                    // .NET reports the parameter of its binder here.
                    ArgumentNullException.ThrowIfNull(types[i], "indexes");
                }
            }

            PropertyInfo match = null;
            foreach (PropertyInfo property in GetProperties(DefaultLookup))
            {
                if (property.Name != name || (returnType != null && property.PropertyType != returnType))
                {
                    continue;
                }
                if (types != null)
                {
                    ParameterInfo[] parameters = property.GetIndexParameters();
                    if (parameters.Length != types.Length)
                    {
                        continue;
                    }
                    bool same = true;
                    for (int i = 0; i < parameters.Length && same; i++)
                    {
                        same = parameters[i].ParameterType == types[i];
                    }
                    if (!same)
                    {
                        continue;
                    }
                }
                if (match != null)
                {
                    throw new AmbiguousMatchException(SR.Format(SR.Arg_AmbiguousMatchException_MemberInfo, match.DeclaringType, match));
                }
                match = property;
            }
            return match;
        }

        public PropertyInfo GetProperty(string name, BindingFlags bindingAttr)
        {
            if (name == null)
            {
                throw new ArgumentNullException("name");
            }

            PropertyInfo match = null;
            PropertyInfo[] properties = GetProperties(bindingAttr);
            bool ignoreCase = (bindingAttr & BindingFlags.IgnoreCase) != 0;
            for (int index = 0; index < properties.Length; index++)
            {
                if (!NamesEqual(properties[index].Name, name, ignoreCase))
                {
                    continue;
                }
                if (match != null)
                {
                    throw new AmbiguousMatchException(SR.Format(SR.Arg_AmbiguousMatchException_MemberInfo, match.DeclaringType, match));
                }

                match = properties[index];
            }

            return match;
        }

        public EventInfo[] GetEvents()
        {
            return GetEvents(DefaultLookup);
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern EventInfo[] GetEvents(BindingFlags bindingAttr);

        public EventInfo GetEvent(string name)
        {
            return GetEvent(name, DefaultLookup);
        }

        public EventInfo GetEvent(string name, BindingFlags bindingAttr)
        {
            if (name == null)
            {
                throw new ArgumentNullException("name");
            }

            EventInfo[] events = GetEvents(bindingAttr);
            bool ignoreCase = (bindingAttr & BindingFlags.IgnoreCase) != 0;
            for (int index = 0; index < events.Length; index++)
            {
                if (NamesEqual(events[index].Name, name, ignoreCase))
                {
                    return events[index];
                }
            }

            return null;
        }

        public Type[] GetNestedTypes()
        {
            return GetNestedTypes(BindingFlags.Public);
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern Type[] GetNestedTypes(BindingFlags bindingAttr);

        public Type GetNestedType(string name)
        {
            return GetNestedType(name, BindingFlags.Public);
        }

        public Type GetNestedType(string name, BindingFlags bindingAttr)
        {
            if (name == null)
            {
                throw new ArgumentNullException("name");
            }

            Type[] nestedTypes = GetNestedTypes(bindingAttr);
            bool ignoreCase = (bindingAttr & BindingFlags.IgnoreCase) != 0;
            for (int index = 0; index < nestedTypes.Length; index++)
            {
                if (NamesEqual(nestedTypes[index].Name, name, ignoreCase))
                {
                    return nestedTypes[index];
                }
            }

            return null;
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern bool IsAssignableFrom(Type type);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern bool IsInstanceOfType(object obj);

        /// <summary>
        /// Gets the Type with the specified name from the specified assembly
        /// </summary>
        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern Type GetTypeFromHandle(RuntimeTypeHandle handle);

        // A subclass of Type that is not a runtime type has no handle, as on .NET.
        public virtual RuntimeTypeHandle TypeHandle
        {
            get
            {
                IntPtr handle = TypeHandleCore();
                if (handle == IntPtr.Zero)
                {
                    throw new NotSupportedException();
                }
                return new RuntimeTypeHandle(handle);
            }
        }

        public static RuntimeTypeHandle GetTypeHandle(object o)
        {
            ArgumentNullException.ThrowIfNull(o);
            return o.GetType().TypeHandle;
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        private extern IntPtr TypeHandleCore();

        /// <summary>
        /// Returns a String representing the name of the current Type
        /// </summary>
        public override string ToString()
        {
            if (HasElementType)
            {
                return GetElementType().ToString() + ElementSuffix();
            }
            if (!IsGenericTypeDefinition)
            {
                return ToStringCore();
            }

            // A generic type definition shows its parameters, as List`1[T].
            Type[] parameters = GetGenericArguments();
            StringBuilder builder = new StringBuilder(ToStringCore());
            builder.Append('[');
            for (int i = 0; i < parameters.Length; i++)
            {
                if (i != 0)
                {
                    builder.Append(',');
                }
                builder.Append(parameters[i].Name);
            }
            return builder.Append(']').ToString();
        }

        /// <summary>
        /// Determines whether two Type objects are equal
        /// </summary>
        public override bool Equals(object obj)
        {
            return obj is Type && Equals((Type)obj);
        }

        public virtual bool Equals(Type other)
        {
            return object.ReferenceEquals(this, other);
        }

        public static bool operator ==(Type left, Type right)
        {
            return object.ReferenceEquals(left, right) || ((object)left != null && left.Equals(right));
        }

        public static bool operator !=(Type left, Type right)
        {
            return !(left == right);
        }

        /// <summary>
        /// Returns the hash code for this instance
        /// </summary>
        public override int GetHashCode()
        {
            string name = FullName;
            if (name == null)
                return 0;
            return name.GetHashCode();
        }

        private static bool NamesEqual(string left, string right, bool ignoreCase)
        {
            if (!ignoreCase)
            {
                return left == right;
            }
            if (left == null || right == null || left.Length != right.Length)
            {
                return false;
            }

            for (int index = 0; index < left.Length; index++)
            {
                char leftCharacter = left[index];
                char rightCharacter = right[index];
                if (leftCharacter >= 'A' && leftCharacter <= 'Z')
                {
                    leftCharacter = (char)(leftCharacter + ('a' - 'A'));
                }
                if (rightCharacter >= 'A' && rightCharacter <= 'Z')
                {
                    rightCharacter = (char)(rightCharacter + ('a' - 'A'));
                }
                if (leftCharacter != rightCharacter)
                {
                    return false;
                }
            }

            return true;
        }
    }
}

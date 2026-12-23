using System.Runtime.CompilerServices;

namespace System.Reflection
{
    /// <summary>
    /// Discovers the attributes of a method and provides access to method metadata
    /// </summary>
    public abstract class MethodBase : MemberInfo
    {
        public abstract MethodAttributes Attributes { get; }

        // The access level is a 3-bit field (ECMA-335 II.23.1.10), not a set of flags.
        public bool IsPublic => (Attributes & MethodAttributes.MemberAccessMask) == MethodAttributes.Public;
        public bool IsPrivate => (Attributes & MethodAttributes.MemberAccessMask) == MethodAttributes.Private;
        public bool IsFamily => (Attributes & MethodAttributes.MemberAccessMask) == MethodAttributes.Family;
        public bool IsAssembly => (Attributes & MethodAttributes.MemberAccessMask) == MethodAttributes.Assembly;
        public bool IsFamilyAndAssembly => (Attributes & MethodAttributes.MemberAccessMask) == MethodAttributes.FamANDAssem;
        public bool IsFamilyOrAssembly => (Attributes & MethodAttributes.MemberAccessMask) == MethodAttributes.FamORAssem;
        public bool IsStatic => (Attributes & MethodAttributes.Static) != 0;
        public bool IsFinal => (Attributes & MethodAttributes.Final) != 0;
        public bool IsVirtual => (Attributes & MethodAttributes.Virtual) != 0;
        public bool IsHideBySig => (Attributes & MethodAttributes.HideBySig) != 0;
        public bool IsAbstract => (Attributes & MethodAttributes.Abstract) != 0;
        public bool IsSpecialName => (Attributes & MethodAttributes.SpecialName) != 0;
        // Only instance constructors, for compatibility with .NET Framework.
        public bool IsConstructor => this is ConstructorInfo && !IsStatic && (Attributes & MethodAttributes.RTSpecialName) == MethodAttributes.RTSpecialName;
        public abstract bool ContainsGenericParameters { get; }

        public abstract ParameterInfo[] GetParameters();

        public abstract object Invoke(object obj, object[] parameters);

        public override bool Equals(object obj) => base.Equals(obj);

        public override int GetHashCode() => base.GetHashCode();

        public static bool operator ==(MethodBase left, MethodBase right)
        {
            return ReferenceEquals(left, right) || (left is not null && right is not null && left.Equals(right));
        }

        public static bool operator !=(MethodBase left, MethodBase right) => !(left == right);
    }
}

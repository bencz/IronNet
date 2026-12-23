using System.Runtime.CompilerServices;

namespace System.Reflection
{
    /// <summary>
    /// Discovers the attributes of a class constructor and provides access to constructor metadata
    /// </summary>
    public abstract class ConstructorInfo : MethodBase
    {
        public override MemberTypes MemberType => MemberTypes.Constructor;

        public object Invoke(object[] parameters)
        {
            return Construct(parameters);
        }

        // Creates an object with this constructor (.NET's Invoke(BindingFlags, Binder, object[], CultureInfo)).
        internal virtual object Construct(object[] parameters)
        {
            throw new NotSupportedException(SR.NotSupported_SubclassOverride);
        }

        public override bool Equals(object obj) => base.Equals(obj);

        public override int GetHashCode() => base.GetHashCode();

        public static bool operator ==(ConstructorInfo left, ConstructorInfo right)
        {
            return ReferenceEquals(left, right) || (left is not null && right is not null && left.Equals(right));
        }

        public static bool operator !=(ConstructorInfo left, ConstructorInfo right) => !(left == right);
    }
}

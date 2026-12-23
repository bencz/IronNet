using System.Runtime.CompilerServices;

namespace System.Reflection
{
    /// <summary>
    /// Discovers the attributes of a method and provides access to method metadata
    /// </summary>
    public abstract class MethodInfo : MethodBase
    {
        public override MemberTypes MemberType => MemberTypes.Method;
        public abstract Type ReturnType { get; }
        public abstract bool IsGenericMethod { get; }
        public abstract bool IsGenericMethodDefinition { get; }
        public abstract Type[] GetGenericArguments();
        public abstract MethodInfo GetGenericMethodDefinition();
        public abstract MethodInfo MakeGenericMethod(params Type[] typeArguments);

        public virtual Delegate CreateDelegate(Type delegateType) => throw new NotSupportedException(SR.NotSupported_SubclassOverride);

        public virtual Delegate CreateDelegate(Type delegateType, object target) => throw new NotSupportedException(SR.NotSupported_SubclassOverride);

        public override bool Equals(object obj) => base.Equals(obj);

        public override int GetHashCode() => base.GetHashCode();

        public static bool operator ==(MethodInfo left, MethodInfo right)
        {
            return ReferenceEquals(left, right) || (left is not null && right is not null && left.Equals(right));
        }

        public static bool operator !=(MethodInfo left, MethodInfo right) => !(left == right);
    }
}

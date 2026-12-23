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
    }
}

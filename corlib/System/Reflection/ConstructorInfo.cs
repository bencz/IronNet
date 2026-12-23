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
            return Invoke(null, parameters);
        }
    }
}

using System.Runtime.CompilerServices;

namespace System.Reflection
{
    /// <summary>
    /// Discovers the attributes of a property and provides access to property metadata
    /// </summary>
    public abstract class PropertyInfo : MemberInfo
    {
        public override MemberTypes MemberType => MemberTypes.Property;
        public abstract Type PropertyType { get; }
        public abstract bool CanRead { get; }
        public abstract bool CanWrite { get; }

        public virtual object GetValue(object obj)
        {
            return GetValue(obj, null);
        }

        public abstract object GetValue(object obj, object[] index);

        public virtual void SetValue(object obj, object value)
        {
            SetValue(obj, value, null);
        }

        public abstract void SetValue(object obj, object value, object[] index);
        public abstract MethodInfo GetGetMethod();
        public abstract MethodInfo GetSetMethod();
        public abstract ParameterInfo[] GetIndexParameters();

        public override bool Equals(object obj) => base.Equals(obj);

        public override int GetHashCode() => base.GetHashCode();

        public static bool operator ==(PropertyInfo left, PropertyInfo right)
        {
            return ReferenceEquals(left, right) || (left is not null && right is not null && left.Equals(right));
        }

        public static bool operator !=(PropertyInfo left, PropertyInfo right) => !(left == right);
    }
}

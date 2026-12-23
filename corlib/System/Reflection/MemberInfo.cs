using System.Runtime.CompilerServices;

namespace System.Reflection
{
    /// <summary>
    /// Discovers the attributes of a member and provides access to member metadata
    /// </summary>
    public abstract class MemberInfo
    {
        private IntPtr _handle;

        protected MemberInfo()
        {
        }

        internal MemberInfo(IntPtr handle)
        {
            _handle = handle;
        }

        protected void SetHandle(IntPtr handle)
        {
            _handle = handle;
        }

        public abstract string Name { get; }
        public abstract Type DeclaringType { get; }
        public abstract MemberTypes MemberType { get; }

        public virtual Type ReflectedType => DeclaringType;

        public override string ToString()
        {
            return Name ?? "MemberInfo";
        }

        public override bool Equals(object obj)
        {
            MemberInfo other = obj as MemberInfo;
            return other is not null && GetType() == other.GetType() && _handle == other._handle;
        }

        public override int GetHashCode()
        {
            return _handle.GetHashCode();
        }

        public static bool operator ==(MemberInfo left, MemberInfo right)
        {
            return ReferenceEquals(left, right) || (left is not null && right is not null && left.Equals(right));
        }

        public static bool operator !=(MemberInfo left, MemberInfo right) => !(left == right);
    }
}

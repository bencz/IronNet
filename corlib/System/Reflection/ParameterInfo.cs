using System.Runtime.CompilerServices;

namespace System.Reflection
{
    /// <summary>
    /// Discovers the attributes of a parameter and provides access to parameter metadata
    /// </summary>
    public class ParameterInfo
    {
        private IntPtr _handle;

        protected ParameterInfo()
        {
        }

        internal ParameterInfo(IntPtr handle)
        {
            _handle = handle;
        }

        public virtual string Name { get; }
        public virtual Type ParameterType { get; }
        public virtual int Position { get; }
        public virtual bool IsOptional { get; }
        public virtual object DefaultValue { get; }

        public override bool Equals(object obj)
        {
            ParameterInfo other = obj as ParameterInfo;
            return other != null && GetType() == other.GetType() && _handle == other._handle;
        }

        public override int GetHashCode()
        {
            return _handle.GetHashCode();
        }
    }
}

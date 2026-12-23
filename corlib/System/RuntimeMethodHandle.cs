namespace System
{
    public struct RuntimeMethodHandle
    {
        internal IntPtr _value;
        public IntPtr Value => _value;

        internal RuntimeMethodHandle(IntPtr value)
        {
            _value = value;
        }
    }
}

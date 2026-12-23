namespace System
{
    public struct RuntimeTypeHandle
    {
        internal IntPtr _value;
        public IntPtr Value => _value;

        internal RuntimeTypeHandle(IntPtr value)
        {
            _value = value;
        }
    }
}

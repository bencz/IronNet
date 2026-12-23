namespace System
{
    public struct RuntimeFieldHandle
    {
        internal IntPtr _value;
        public IntPtr Value => _value;

        internal RuntimeFieldHandle(IntPtr value)
        {
            _value = value;
        }
    }
}

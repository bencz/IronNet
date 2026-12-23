namespace System.Runtime.InteropServices
{
    /// <summary>
    /// Wraps a managed object holding a handle to a resource
    /// </summary>
    public abstract class SafeHandle : IDisposable
    {
        protected IntPtr handle;
        private bool _ownsHandle;
        private bool _disposed;

        protected SafeHandle(IntPtr invalidHandleValue, bool ownsHandle)
        {
            handle = invalidHandleValue;
            _ownsHandle = ownsHandle;
        }

        public bool IsClosed => _disposed;
        public abstract bool IsInvalid { get; }

        public IntPtr DangerousGetHandle()
        {
            return handle;
        }

        public void DangerousAddRef(ref bool success)
        {
            success = true;
        }

        public void DangerousRelease()
        {
        }

        public void SetHandleAsInvalid()
        {
            _disposed = true;
        }

        protected void SetHandle(IntPtr handle)
        {
            this.handle = handle;
        }

        protected abstract bool ReleaseHandle();

        public void Close()
        {
            Dispose(true);
        }

        public void Dispose()
        {
            Dispose(true);
            GC.SuppressFinalize(this);
        }

        protected virtual void Dispose(bool disposing)
        {
            if (!_disposed && _ownsHandle && !IsInvalid)
            {
                ReleaseHandle();
            }
            _disposed = true;
        }

        ~SafeHandle()
        {
            Dispose(false);
        }
    }
}

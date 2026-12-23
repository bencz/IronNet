namespace System.Threading
{
    public class SynchronizationContext
    {
        public static SynchronizationContext Current => Thread.CurrentThread._synchronizationContext;

        public static void SetSynchronizationContext(SynchronizationContext syncContext)
        {
            Thread.CurrentThread._synchronizationContext = syncContext;
        }

        public virtual void Send(SendOrPostCallback callback, object state)
        {
            if (callback == null)
            {
                throw new ArgumentNullException("callback");
            }

            callback(state);
        }

        public virtual void Post(SendOrPostCallback callback, object state)
        {
            if (callback == null)
            {
                throw new ArgumentNullException("callback");
            }

            ThreadPool.QueueUserWorkItem(s => callback(s), state);
        }

        public virtual SynchronizationContext CreateCopy()
        {
            return new SynchronizationContext();
        }

        public virtual void OperationStarted()
        {
            // The base context does not track operations; derived dispatchers can override this notification.
        }

        public virtual void OperationCompleted()
        {
            // The base context does not track operations; derived dispatchers can override this notification.
        }
    }
}

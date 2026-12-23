using System.Runtime.CompilerServices;

namespace System.Threading
{
    /// <summary>
    /// Notifies one or more waiting threads that an event has occurred
    /// </summary>
    public sealed class ManualResetEvent : EventWaitHandle
    {
        public ManualResetEvent(bool initialState) : base(initialState, EventResetMode.ManualReset)
        {
        }
    }
}

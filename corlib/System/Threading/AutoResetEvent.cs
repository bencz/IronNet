using System.Runtime.CompilerServices;

namespace System.Threading
{
    /// <summary>
    /// Represents a thread synchronization event that resets automatically
    /// </summary>
    public sealed class AutoResetEvent : EventWaitHandle
    {
        public AutoResetEvent(bool initialState) : base(initialState, EventResetMode.AutoReset)
        {
        }
    }
}

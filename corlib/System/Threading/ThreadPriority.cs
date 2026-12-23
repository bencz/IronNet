using System.Runtime.CompilerServices;

namespace System.Threading
{
    /// <summary>
    /// Specifies the scheduling priority of a Thread
    /// </summary>
    public enum ThreadPriority
    {
        Lowest = 0,
        BelowNormal = 1,
        Normal = 2,
        AboveNormal = 3,
        Highest = 4
    }
}

namespace System.Collections.Generic
{
    /// <summary>
    /// Supports a simple iteration over a generic collection
    /// </summary>
    public interface IEnumerator<out T> : IEnumerator, IDisposable
    {
        new T Current { get; }
    }
}

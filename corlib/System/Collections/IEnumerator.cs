namespace System.Collections
{
    /// <summary>
    /// Supports a simple iteration over a non-generic collection
    /// </summary>
    public interface IEnumerator
    {
        object Current { get; }
        bool MoveNext();
        void Reset();
    }
}

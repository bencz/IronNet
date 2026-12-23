namespace System.Collections
{
    /// <summary>
    /// Exposes an enumerator, which supports a simple iteration over a non-generic collection
    /// </summary>
    public interface IEnumerable
    {
        IEnumerator GetEnumerator();
    }
}

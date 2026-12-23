namespace System.Collections
{
    /// <summary>
    /// Defines size, enumerators, and synchronization methods for all nongeneric collections
    /// </summary>
    public interface ICollection : IEnumerable
    {
        int Count { get; }
        bool IsSynchronized { get; }
        object SyncRoot { get; }
        void CopyTo(Array array, int index);
    }
}

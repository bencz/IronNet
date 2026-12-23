namespace System.Collections.Generic
{
    /// <summary>
    /// Represents a collection of objects that can be individually accessed by index
    /// </summary>
    public interface IList<T> : ICollection<T>
    {
        T this[int index] { get; set; }
        int IndexOf(T item);
        void Insert(int index, T item);
        void RemoveAt(int index);
    }
}

namespace System.Collections
{
    /// <summary>
    /// Defines methods to support the comparison of objects for equality
    /// </summary>
    public interface IEqualityComparer
    {
        bool Equals(object x, object y);
        int GetHashCode(object obj);
    }
}

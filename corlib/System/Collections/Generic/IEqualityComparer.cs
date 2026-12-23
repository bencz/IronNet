namespace System.Collections.Generic
{
    /// <summary>
    /// Defines methods to support the comparison of objects for equality
    /// </summary>
    public interface IEqualityComparer<in T>
    {
        bool Equals(T x, T y);
        int GetHashCode(T obj);
    }
}

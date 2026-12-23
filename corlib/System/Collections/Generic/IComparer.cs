namespace System.Collections.Generic
{
    /// <summary>
    /// Defines a generalized comparison method
    /// </summary>
    public interface IComparer<in T>
    {
        int Compare(T x, T y);
    }
}

namespace System
{
    /// <summary>
    /// Defines a generalized type-specific comparison method
    /// </summary>
    public interface IComparable
    {
        int CompareTo(object obj);
    }

    /// <summary>
    /// Defines a generalized comparison method
    /// </summary>
    public interface IComparable<in T>
    {
        int CompareTo(T other);
    }
}

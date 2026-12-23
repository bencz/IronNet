namespace System
{
    /// <summary>
    /// Defines a method that a type implements to compare two objects
    /// </summary>
    public interface IEquatable<T>
    {
        bool Equals(T other);
    }
}

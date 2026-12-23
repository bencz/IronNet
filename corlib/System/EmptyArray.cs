namespace System
{
    // The array Array.Empty<T> returns: one per element type.
    internal static class EmptyArray<T>
    {
        internal static readonly T[] Value = new T[0];
    }
}

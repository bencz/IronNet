namespace System.Collections
{
    /// <summary>
    /// Exposes a method that compares two objects
    /// </summary>
    public interface IComparer
    {
        int Compare(object x, object y);
    }
}

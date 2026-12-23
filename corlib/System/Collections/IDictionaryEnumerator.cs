namespace System.Collections
{
    /// <summary>
    /// Enumerates the elements of a nongeneric dictionary
    /// </summary>
    public interface IDictionaryEnumerator : IEnumerator
    {
        DictionaryEntry Entry { get; }
        object Key { get; }
        object Value { get; }
    }
}

namespace System.Collections
{
    /// <summary>
    /// Represents a collection of key/value pairs that are sorted by key
    /// </summary>
    public struct DictionaryEntry
    {
        public object Key { get; set; }
        public object Value { get; set; }

        public DictionaryEntry(object key, object value)
        {
            Key = key;
            Value = value;
        }
    }
}

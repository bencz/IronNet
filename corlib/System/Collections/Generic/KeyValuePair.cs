namespace System.Collections.Generic
{
    /// <summary>
    /// Defines a key/value pair that can be set or retrieved
    /// </summary>
    public struct KeyValuePair<TKey, TValue>
    {
        public TKey Key { get; }
        public TValue Value { get; }

        public KeyValuePair(TKey key, TValue value)
        {
            Key = key;
            Value = value;
        }

        public override string ToString()
        {
            return "[" + Key?.ToString() + ", " + Value?.ToString() + "]";
        }
    }
}

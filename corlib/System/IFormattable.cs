namespace System
{
    /// <summary>
    /// Provides functionality to format the value of an object into a string representation
    /// </summary>
    public interface IFormattable
    {
        string ToString(string format, IFormatProvider formatProvider);
    }
}

namespace System
{
    /// <summary>
    /// Provides a mechanism for retrieving an object to control formatting
    /// </summary>
    public interface IFormatProvider
    {
        object GetFormat(Type formatType);
    }
}

namespace System
{
    /// <summary>
    /// Provides a mechanism for asynchronously releasing unmanaged resources.
    /// </summary>
    public interface IAsyncDisposable
    {
        Threading.Tasks.ValueTask DisposeAsync();
    }
}

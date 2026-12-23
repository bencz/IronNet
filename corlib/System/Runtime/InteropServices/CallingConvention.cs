namespace System.Runtime.InteropServices
{
    /// <summary>
    /// Specifies the calling convention required to call methods implemented in unmanaged code
    /// </summary>
    public enum CallingConvention
    {
        Winapi = 1,
        Cdecl = 2,
        StdCall = 3,
        ThisCall = 4,
        FastCall = 5
    }
}

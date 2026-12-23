using System.Runtime.CompilerServices;

namespace System
{
    // The native services that .NET reaches through its Interop class, as internal calls (src/corlib/environment.c).
    internal static class Interop
    {
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern unsafe void GetRandomBytes(byte* buffer, int length);
    }
}

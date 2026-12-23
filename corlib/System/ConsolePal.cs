using System.Runtime.CompilerServices;

namespace System
{
    // The byte level of the standard streams (src/corlib/console.c). Stream numbers: 0 input, 1 output, 2 error.
    internal static class ConsolePal
    {
        internal const int StdIn = 0;
        internal const int StdOut = 1;
        internal const int StdErr = 2;

        // Writes value to stream 1 or 2 as UTF-8, lone surrogates as U+FFFD.
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void WriteString(int stream, string value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void WriteBytes(int stream, byte[] buffer, int offset, int count);

        // Reads up to count bytes from standard input, stopping after a newline; 0 at the end of the input. Other
        // managed threads run while it waits.
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern int ReadBytes(byte[] buffer, int count);
    }
}

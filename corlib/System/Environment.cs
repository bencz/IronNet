using System.Runtime.CompilerServices;

namespace System
{
    public static class Environment
    {
        // The POSIX line terminator; the platform layer does not report another one yet (docs/review/managed-corlib.md).
        public static string NewLine => "\n";

        public static int CurrentManagedThreadId => Threading.Thread.CurrentThread.ManagedThreadId;

        // Milliseconds since an unspecified start, wrapping as an Int32 like .NET's.
        public extern static int TickCount
        {
            [MethodImpl(MethodImplOptions.InternalCall)]
            get;
        }

        public static long TickCount64 => Diagnostics.Stopwatch.GetTimestamp() / (Diagnostics.Stopwatch.Frequency / 1000);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern void Exit(int exitCode);

        public static void FailFast(string message)
        {
            FailFast(message, null);
        }

        // Ends the process at once, without running finally blocks or finalizers, after writing "Process terminated.",
        // the message and the exception to standard error as .NET does. .NET also writes the stack of the caller, which
        // the VM does not record yet (docs/review/managed-corlib.md, "Exceptions have no stack traces").
        public static void FailFast(string message, Exception exception)
        {
            string text = "Process terminated." + NewLine + (message ?? FailFastDefaultMessage);
            if (exception != null)
            {
                text += NewLine + exception.ToString();
            }
            FailFastCore(text);
        }

        // The text CoreCLR writes for a null message (a native resource, with COR_E_FAILFAST).
        private const string FailFastDefaultMessage = "Runtime operation halted by call to System.Environment.FailFast(). (0x80131623)";

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern void FailFastCore(string text);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern long GetUtcNowTicks();

        public extern static string CurrentDirectory
        {
            [MethodImpl(MethodImplOptions.InternalCall)]
            get;
        }

        public static bool Is64BitProcess => IntPtr.Size == 8;
    }
}

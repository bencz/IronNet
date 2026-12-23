using System;
using System.Runtime.CompilerServices;
using System.Threading;

// An unhandled exception in Main ends the process at once: .NET does not wait for the finalizer that is running.
sealed class Slow
{
    public static readonly ManualResetEvent Started = new ManualResetEvent(false);
    public static readonly ManualResetEvent Release = new ManualResetEvent(false);

    ~Slow()
    {
        Started.Set();
        Release.WaitOne();
        Thread.Sleep(3000);
        Console.WriteLine("Slow finalizer finished");
    }
}

static class FinalizerAtFailedExitTest
{
    [MethodImpl(MethodImplOptions.NoInlining)]
    static void MakeSlow()
    {
        new Slow();
    }

    static void Main()
    {
        MakeSlow();
        GC.Collect();
        Console.WriteLine("Slow finalizer started: " + Slow.Started.WaitOne(10000));
        Slow.Release.Set();
        throw new InvalidOperationException("Main failed");
    }
}

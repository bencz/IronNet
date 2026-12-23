using System;
using System.Runtime.CompilerServices;
using System.Threading;

// At exit .NET lets the finalizer that is running complete and runs none of the finalizers queued behind it.
sealed class Slow
{
    public static readonly ManualResetEvent Started = new ManualResetEvent(false);

    ~Slow()
    {
        Started.Set();
        Thread.Sleep(3000);
        Console.WriteLine("Slow finalizer finished");
    }
}

sealed class Queued
{
    ~Queued()
    {
        Console.WriteLine("Queued finalizer ran");
    }
}

static class FinalizerAtExitTest
{
    [MethodImpl(MethodImplOptions.NoInlining)]
    static void MakeSlow()
    {
        new Slow();
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static void MakeQueued()
    {
        new Queued();
    }

    static void Main()
    {
        MakeSlow();
        GC.Collect();
        Console.WriteLine("Slow finalizer started: " + Slow.Started.WaitOne(10000));
        MakeQueued();
        GC.Collect();
        Console.WriteLine("Main returns");
    }
}

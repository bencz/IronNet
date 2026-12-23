using System;
using System.Runtime.CompilerServices;
using System.Threading;

// A finished and joined thread whose Thread object is no longer referenced keeps nothing alive: the objects its start
// delegate captured are collected (their finalizers run).
sealed class Payload
{
    public static int Finalized;
    public readonly byte[] Data = new byte[64 * 1024];

    ~Payload()
    {
        Interlocked.Increment(ref Finalized);
    }
}

static class ThreadContextReleaseTest
{
    static int s_total;

    [MethodImpl(MethodImplOptions.NoInlining)]
    static void RunThreads(int count)
    {
        for (int i = 0; i < count; i++)
        {
            Payload payload = new Payload();
            Thread thread = new Thread(() => Interlocked.Add(ref s_total, payload.Data.Length));
            thread.Start();
            thread.Join();
        }
    }

    static void Main()
    {
        RunThreads(200);
        GC.Collect();
        GC.WaitForPendingFinalizers();
        GC.Collect();
        Console.WriteLine("Bytes seen by the threads: " + s_total);
        Console.WriteLine("Payloads finalized: " + Payload.Finalized);
    }
}

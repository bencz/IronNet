using System;
using System.Runtime.CompilerServices;
using System.Threading;

// Finalizers run on their own thread: a finalizer that blocks delays only the finalizers queued after it, while the
// program keeps allocating and collecting; GC.WaitForPendingFinalizers called inside a finalizer returns at once; and
// an object suppressed after it was queued is skipped, as .NET does; and finalizers that take a lock the collecting
// thread holds wait for it instead of running inside its critical section.
sealed class Blocker
{
    public static readonly ManualResetEvent Started = new ManualResetEvent(false);
    public static readonly ManualResetEvent Release = new ManualResetEvent(false);

    ~Blocker()
    {
        Started.Set();
        Release.WaitOne();
    }
}

sealed class Victim
{
    public static bool Ran;

    ~Victim()
    {
        Ran = true;
    }
}

sealed class Waiter
{
    public static readonly ManualResetEvent Done = new ManualResetEvent(false);
    public static bool OnFinalizerThread;

    ~Waiter()
    {
        GC.WaitForPendingFinalizers();
        OnFinalizerThread = Thread.CurrentThread.IsBackground;
        Done.Set();
    }
}

sealed class Locker
{
    public static readonly object Gate = new object();
    public static bool InCritical;
    public static int Runs;
    public static int RanInsideCritical;

    ~Locker()
    {
        lock (Gate)
        {
            Runs++;
            if (InCritical)
            {
                RanInsideCritical++;
            }
        }
    }
}

static class FinalizerThreadTest
{
    [MethodImpl(MethodImplOptions.NoInlining)]
    static void MakeLockers()
    {
        for (int i = 0; i < 200; i++)
        {
            new Locker();
        }
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static void MakeBlocker()
    {
        new Blocker();
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static WeakReference MakeVictim()
    {
        return new WeakReference(new Victim(), true);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static void MakeWaiter()
    {
        new Waiter();
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static int Churn()
    {
        int total = 0;

        for (int i = 0; i < 1000; i++)
        {
            total += new int[16].Length;
        }
        GC.Collect();
        return total;
    }

    static void Main()
    {
        MakeBlocker();
        GC.Collect();
        Console.WriteLine("Blocking finalizer started: " + Blocker.Started.WaitOne(10000));
        Console.WriteLine("Allocations while it blocks: " + Churn());

        WeakReference victimReference = MakeVictim();
        GC.Collect();
        object victim = victimReference.Target;
        Console.WriteLine("Queued object reachable through a long weak reference: " + (victim != null));
        GC.SuppressFinalize(victim);
        Blocker.Release.Set();
        GC.WaitForPendingFinalizers();
        Console.WriteLine("Finalizer of the object suppressed while queued ran: " + Victim.Ran);
        GC.KeepAlive(victim);

        MakeWaiter();
        GC.Collect();
        Console.WriteLine("Wait inside a finalizer returned: " + Waiter.Done.WaitOne(10000));
        Console.WriteLine("Finalizer thread is a background thread: " + Waiter.OnFinalizerThread);

        lock (Locker.Gate)
        {
            Locker.InCritical = true;
            MakeLockers();
            GC.Collect();
            Thread.Sleep(50);
            Locker.InCritical = false;
        }
        GC.WaitForPendingFinalizers();
        Console.WriteLine("Lock-taking finalizers run: " + Locker.Runs + ", inside the collector's critical section: " + Locker.RanInsideCritical);
    }
}

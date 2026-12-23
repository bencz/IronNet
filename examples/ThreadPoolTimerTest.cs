using System;
using System.Globalization;
using System.Threading;

// ThreadPool and Timer against .NET: queued work items all run (with the queuing thread's culture, or none when
// unsafe), on background threads; the minimum and maximum thread settings; blocked work items do not starve later ones
// (the pool adds workers); periodic, one-shot and stopped timers; Change and Dispose(WaitHandle) after disposal; the
// argument checks of the Timer constructors and methods; Timeout's constants.
class ThreadPoolTimerTest
{
    static void Report(Action action)
    {
        try
        {
            action();
            Console.WriteLine("no throw");
        }
        catch (Exception e)
        {
            Console.WriteLine(e.GetType().Name + ": " + e.Message.Replace("\n", " "));
        }
    }

    static void Main()
    {
        ManualResetEvent done = new ManualResetEvent(false);
        int sum = 0;
        object gate = new object();
        for (int i = 0; i < 100; i++)
        {
            ThreadPool.QueueUserWorkItem(s =>
            {
                lock (gate)
                {
                    sum += (int)s;
                    if (sum == 4950)
                    {
                        done.Set();
                    }
                }
            }, i);
        }
        done.WaitOne();
        Console.WriteLine(sum);

        AutoResetEvent unsafeDone = new AutoResetEvent(false);
        ThreadPool.UnsafeQueueUserWorkItem(s =>
        {
            Console.WriteLine("unsafe " + s + " " + Thread.CurrentThread.IsBackground);
            unsafeDone.Set();
        }, "x");
        unsafeDone.WaitOne();
        Report(() => ThreadPool.QueueUserWorkItem(null));
        ThreadPool.GetMaxThreads(out int maxWorkers, out int maxPorts);
        Console.WriteLine(ThreadPool.SetMaxThreads(maxWorkers, maxPorts) + " " + ThreadPool.SetMinThreads(-1, 0) + " " + ThreadPool.SetMaxThreads(0, 0));

        int ticks = 0;
        ManualResetEvent threeTicks = new ManualResetEvent(false);
        Timer periodic = new Timer(s =>
        {
            if (Interlocked.Increment(ref ticks) == 3)
            {
                threeTicks.Set();
            }
        }, null, 10, 10);
        threeTicks.WaitOne();
        Console.WriteLine("ticks>=3 " + (ticks >= 3));
        ManualResetEvent disposed = new ManualResetEvent(false);
        Console.WriteLine(periodic.Dispose(disposed) + " " + disposed.WaitOne(5000) + " " + periodic.Dispose(disposed) + " " + periodic.Change(1, 1));
        periodic.Dispose();

        ManualResetEvent onceFired = new ManualResetEvent(false);
        int fired = 0;
        Timer once = new Timer(s =>
        {
            Interlocked.Increment(ref fired);
            onceFired.Set();
        }, null, 5, 0);
        onceFired.WaitOne();
        Thread.Sleep(50);
        Console.WriteLine("once " + fired);
        once.Dispose();

        ManualResetEvent selfFired = new ManualResetEvent(false);
        Timer self = null;
        self = new Timer(s =>
        {
            Console.WriteLine("state is timer " + ReferenceEquals(s, self));
            selfFired.Set();
        });
        Console.WriteLine(self.Change(5, Timeout.Infinite));
        selfFired.WaitOne();
        self.Dispose();

        Timer never = new Timer(s => Console.WriteLine("never"), null, Timeout.Infinite, Timeout.Infinite);
        never.Change(50, 0);
        never.Change(Timeout.Infinite, 0);
        Thread.Sleep(100);
        never.Dispose();

        Report(() => new Timer(null, null, 0, 0));
        Report(() => new Timer(s => { }, null, -2, 0));
        Report(() => new Timer(s => { }, null, 0L, 4294967295L));
        Report(() => new Timer(s => { }, null, TimeSpan.FromMilliseconds(-2), TimeSpan.Zero));
        Report(() => new Timer(s => { }).Change(-2, 0));
        Report(() => new Timer(s => { }).Dispose(null));

        CultureInfo.CurrentCulture = CultureInfo.InvariantCulture;
        ManualResetEvent cultureSeen = new ManualResetEvent(false);
        ThreadPool.QueueUserWorkItem(s =>
        {
            Console.WriteLine("culture '" + CultureInfo.CurrentCulture.Name + "'");
            cultureSeen.Set();
        });
        cultureSeen.WaitOne();
        Console.WriteLine(Timeout.Infinite + " " + Timeout.InfiniteTimeSpan);

        ManualResetEvent release = new ManualResetEvent(false);
        ManualResetEvent allStarted = new ManualResetEvent(false);
        int started = 0;
        for (int i = 0; i < 6; i++)
        {
            ThreadPool.QueueUserWorkItem(s =>
            {
                if (Interlocked.Increment(ref started) == 6)
                {
                    allStarted.Set();
                }
                release.WaitOne();
            });
        }
        Console.WriteLine("all started " + allStarted.WaitOne(10000));
        release.Set();
    }
}

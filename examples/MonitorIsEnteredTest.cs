using System;
using System.Threading;

// Monitor.IsEntered against .NET: ownership by the current thread, recursion, an object that was never locked, another
// thread that observes a lock it does not hold, and the null argument.
class MonitorIsEnteredTest
{
    static void Main()
    {
        object gate = new object();
        Console.WriteLine("never locked: " + Monitor.IsEntered(gate));
        lock (gate)
        {
            Console.WriteLine("inside lock: " + Monitor.IsEntered(gate));
            Monitor.Enter(gate);
            Monitor.Exit(gate);
            Console.WriteLine("after inner exit: " + Monitor.IsEntered(gate));

            bool seenByOther = true;
            Thread other = new Thread(() => { seenByOther = Monitor.IsEntered(gate); });
            other.Start();
            other.Join();
            Console.WriteLine("other thread: " + seenByOther);
        }
        Console.WriteLine("after lock: " + Monitor.IsEntered(gate));

        using (ManualResetEvent held = new ManualResetEvent(false))
        using (ManualResetEvent release = new ManualResetEvent(false))
        {
            Thread owner = new Thread(() =>
            {
                lock (gate)
                {
                    held.Set();
                    release.WaitOne();
                }
            });
            owner.Start();
            held.WaitOne();
            Console.WriteLine("held by other: " + Monitor.IsEntered(gate) + " " + Monitor.TryEnter(gate));
            release.Set();
            owner.Join();
        }

        try
        {
            Monitor.IsEntered(null);
        }
        catch (ArgumentNullException e)
        {
            Console.WriteLine(e.GetType().Name + " " + e.ParamName + ": " + e.Message);
        }
    }
}

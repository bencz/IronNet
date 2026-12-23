using System;
using System.Threading;

// Thread.IsBackground against .NET: the flag set before Start reaches the started thread, it can be changed while the
// thread runs, reading or writing it on a finished thread throws ThreadStateException, and a background thread still
// blocked when Main returns does not keep the process alive.
class ThreadBackgroundTest
{
    static void Main()
    {
        Thread finished = new Thread(() => Console.WriteLine("in " + Thread.CurrentThread.IsBackground));
        Console.WriteLine(finished.IsBackground);
        finished.IsBackground = true;
        Console.WriteLine(finished.IsBackground);
        finished.Start();
        finished.Join();
        try
        {
            Console.WriteLine(finished.IsBackground);
        }
        catch (ThreadStateException e)
        {
            Console.WriteLine(e.GetType().Name + ": " + e.Message);
        }
        try
        {
            finished.IsBackground = false;
        }
        catch (ThreadStateException e)
        {
            Console.WriteLine(e.GetType().Name + ": " + e.Message);
        }
        Console.WriteLine(Thread.CurrentThread.IsBackground);

        object gate = new object();
        Thread blocked = new Thread(() =>
        {
            lock (gate)
            {
                Monitor.Wait(gate);
            }
        });
        blocked.IsBackground = true;
        blocked.Start();
        Thread.Sleep(50);
        blocked.IsBackground = false;
        Console.WriteLine(blocked.IsBackground);
        blocked.IsBackground = true;
        Console.WriteLine(blocked.IsBackground + " end");
    }
}

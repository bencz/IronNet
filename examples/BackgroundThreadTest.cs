using System;
using System.Threading;

// When Main returns, .NET waits for the foreground threads and ends the process without waiting for the background
// ones: a background thread blocked forever does not keep the process alive, and a foreground thread still finishes.
class BackgroundThreadTest
{
    static readonly object Gate = new object();

    static void Main()
    {
        Thread blocked = new Thread(() =>
        {
            lock (Gate)
            {
                Monitor.Wait(Gate);
            }
            Console.WriteLine("never printed");
        });
        Console.WriteLine("default background: " + blocked.IsBackground);
        blocked.IsBackground = true;
        blocked.Start();
        Console.WriteLine("background after start: " + blocked.IsBackground);

        Thread late = new Thread(() =>
        {
            Thread.Sleep(200);
            Console.WriteLine("foreground done");
        });
        late.Start();
        Thread.Sleep(50);
        Console.WriteLine("main done");
    }
}

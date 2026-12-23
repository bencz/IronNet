using System;
using System.Threading;

class ThreadChurnTest
{
    static int s_count;

    static void Work()
    {
        Interlocked.Increment(ref s_count);
    }

    // Many short-lived threads, one after another: each finished thread must release its interpreter memory.
    static int Main()
    {
        for (int i = 0; i < 2000; i++)
        {
            Thread thread = new Thread(Work);
            thread.Start();
            thread.Join();
        }
        Console.WriteLine("threads run: " + s_count);
        return 0;
    }
}

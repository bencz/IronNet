using System;
using System.Threading;

static class Slow
{
    public static int Value;

    // Long enough that the other thread reaches Slow.Value while this initializer still runs.
    static Slow()
    {
        long sum = 0;
        for (int i = 0; i < 300000; i++)
        {
            sum += i & 3;
        }
        Value = sum > 0 ? 42 : 0;
    }
}

class TypeInitWaitTest
{
    static volatile bool started;

    static int Main()
    {
        int seen = -1;
        Thread worker = new Thread(() =>
        {
            started = true;
            seen = Slow.Value;
        });
        worker.Start();
        while (!started)
        {
        }

        int mine = Slow.Value;
        worker.Join();
        Console.WriteLine("main=" + mine + " worker=" + seen);
        return 0;
    }
}

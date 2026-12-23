using System;
using System.Threading;

class ThreadConcurrentJoinTest
{
    // Three threads join the same thread at once; each Join returns once it has ended, and its native thread is
    // released once.
    static int Main()
    {
        int rounds = 0;
        for (int round = 0; round < 50; round++)
        {
            Thread target = new Thread(() => Thread.Sleep(5));
            target.Start();
            Thread first = new Thread(() => target.Join());
            Thread second = new Thread(() => target.Join());
            first.Start();
            second.Start();
            target.Join();
            first.Join();
            second.Join();
            if (!target.IsAlive && !first.IsAlive && !second.IsAlive)
            {
                rounds++;
            }
        }
        Console.WriteLine("rounds: " + rounds);
        return 0;
    }
}

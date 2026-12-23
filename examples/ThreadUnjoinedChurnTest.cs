using System;
using System.Threading;
using System.Threading.Tasks;

class ThreadUnjoinedChurnTest
{
    static readonly object s_gate = new object();
    static int s_finished;

    static void Work()
    {
        lock (s_gate)
        {
            s_finished++;
            Monitor.Pulse(s_gate);
        }
    }

    static async Task<int> YieldLoop(int count)
    {
        int sum = 0;
        for (int i = 0; i < count; i++)
        {
            await Task.Yield();
            sum += i;
        }
        return sum;
    }

    // Threads that end without anyone calling Join, as task continuations do: each must give its native thread back, or
    // a 32-bit process runs out of address space after a few hundred of them.
    static int Main()
    {
        for (int i = 0; i < 500; i++)
        {
            new Thread(Work).Start();
            lock (s_gate)
            {
                while (s_finished <= i)
                {
                    Monitor.Wait(s_gate);
                }
            }
        }
        Console.WriteLine("threads finished: " + s_finished);

        Task<int>[] runs = new Task<int>[100];
        for (int i = 0; i < runs.Length; i++)
        {
            int value = i;
            runs[i] = Task.Run(() => value * 2);
        }
        Task.WaitAll(runs);
        Console.WriteLine("Task.Run results: " + runs[99].Result);

        Task<int> chain = Task.FromResult(0);
        for (int i = 0; i < 200; i++)
        {
            chain = chain.ContinueWith(previous => previous.Result + 1);
        }
        Console.WriteLine("ContinueWith chain: " + chain.Result);
        Console.WriteLine("await Task.Yield loop: " + YieldLoop(200).Result);
        return 0;
    }
}

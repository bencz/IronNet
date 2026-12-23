using System;
using System.Threading;
using System.Threading.Tasks;

// Task scheduling on the thread pool and the timer queue: awaits that suspend (Task.Yield), Task.Run fan-out and
// fan-in, a continuation chain, short delays and CancelAfter timers.
class Async
{
    static async Task<int> YieldLoop(int n)
    {
        int sum = 0;
        for (int i = 0; i < n; i++)
        {
            await Task.Yield();
            sum += i;
        }
        return sum;
    }

    static async Task<int> Delays(int n)
    {
        int count = 0;
        for (int i = 0; i < n; i++)
        {
            await Task.Delay(1);
            count++;
        }
        return count;
    }

    static void Main(string[] args)
    {
        int scale = args.Length > 0 ? int.Parse(args[0]) : 1;
        long total = 0;
        for (int round = 0; round < scale; round++)
        {
            total += YieldLoop(200).Result;

            Task<int>[] tasks = new Task<int>[100];
            for (int i = 0; i < tasks.Length; i++)
            {
                int value = i;
                tasks[i] = Task.Run(() => value * 2);
            }
            Task.WaitAll(tasks);
            foreach (Task<int> task in tasks)
            {
                total += task.Result;
            }

            Task<int> chain = Task.FromResult(0);
            for (int i = 0; i < 100; i++)
            {
                chain = chain.ContinueWith(previous => previous.Result + 1);
            }
            total += chain.Result;

            total += Delays(20).Result;

            int canceled = 0;
            for (int i = 0; i < 20; i++)
            {
                using (CancellationTokenSource source = new CancellationTokenSource())
                {
                    source.CancelAfter(1);
                    try
                    {
                        Task.Delay(-1, source.Token).Wait();
                    }
                    catch (AggregateException)
                    {
                        canceled++;
                    }
                }
            }
            total += canceled;
        }
        Console.WriteLine("total " + total);
    }
}

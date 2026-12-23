using System;
using System.Globalization;
using System.Threading;
using System.Threading.Tasks;

// CultureInfo.CurrentCulture flows as .NET flows it with the ExecutionContext: to await continuations, Task.Run,
// ContinueWith and new threads, captured when the work is created; a culture set on another thread does not flow back.
class CultureFlowTest
{
    static async Task Main()
    {
        CultureInfo custom = (CultureInfo)CultureInfo.InvariantCulture.Clone();
        custom.NumberFormat.NumberDecimalSeparator = ",";
        CultureInfo.CurrentCulture = custom;
        Console.WriteLine("main " + 1.5.ToString());

        await Task.Delay(10);
        Console.WriteLine("after await " + 1.5.ToString());
        Console.WriteLine("run " + await Task.Run(() => 1.5.ToString()));

        string onThread = null;
        Thread thread = new Thread(() =>
        {
            onThread = 1.5.ToString();
            CultureInfo.CurrentCulture = CultureInfo.InvariantCulture;
        });
        thread.Start();
        thread.Join();
        Console.WriteLine("thread " + onThread + " main still " + 1.5.ToString());

        Task<string> continuation = Task.Run(() => 0).ContinueWith(_ => 2.5.ToString());
        Console.WriteLine("continuation " + await continuation);

        Task<string> later = Task.Run(() =>
        {
            Thread.Sleep(20);
            return 3.5.ToString();
        });
        CultureInfo.CurrentCulture = CultureInfo.InvariantCulture;
        Console.WriteLine("captured at creation " + await later + " now " + 1.5.ToString());
    }
}

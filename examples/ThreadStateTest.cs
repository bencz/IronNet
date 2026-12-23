using System;
using System.Threading;

class ThreadStateTest
{
    static void Report(string label, Action action)
    {
        try
        {
            action();
            Console.WriteLine(label + ": no exception");
        }
        catch (Exception exception)
        {
            Console.WriteLine(label + ": " + exception.GetType().FullName + ": " + exception.Message);
        }
    }

    static void Nothing()
    {
    }

    static int Main()
    {
        Report("Starting a finished thread", () =>
        {
            Thread thread = new Thread(Nothing);
            thread.Start();
            thread.Join();
            thread.Start();
        });
        Report("Joining a thread that was never started", () => new Thread(Nothing).Join());
        Report("Joining with a timeout a thread that was never started", () => new Thread(Nothing).Join(10));
        return 0;
    }
}

using System;
using System.Runtime.CompilerServices;
using System.Threading;
using System.Threading.Tasks;

// TaskScheduler.UnobservedTaskException: raised by the finalizer of a faulted task whose exception nobody observed, with
// the task as sender and an AggregateException of its exceptions; not raised once Exception, Wait, Result or an await
// observed it, nor for a canceled task. SetObserved marks the event as observed.
class UnobservedTaskExceptionTest
{
    static int s_raised;
    static string s_last;

    static void OnUnobserved(object sender, UnobservedTaskExceptionEventArgs e)
    {
        Interlocked.Increment(ref s_raised);
        AggregateException exception = e.Exception;
        s_last = "sender is a Task: " + (sender is Task) + ", observed before SetObserved: " + e.Observed + ", inner " + exception.InnerExceptions.Count +
                 " " + exception.InnerException.GetType().Name + " " + exception.InnerException.Message + ", message: " + exception.Message;
        e.SetObserved();
        s_last += ", observed after SetObserved: " + e.Observed;
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static void Fault(string scenario)
    {
        switch (scenario)
        {
            case "unobserved":
                Task.FromException(new InvalidOperationException("never observed"));
                break;
            case "two exceptions":
                TaskCompletionSource<int> source = new TaskCompletionSource<int>();
                source.SetException(new Exception[] { new FormatException("a"), new InvalidOperationException("b") });
                break;
            case "Exception read":
                AggregateException unused = Task.FromException(new InvalidOperationException("read")).Exception;
                break;
            case "Wait":
                try
                {
                    Task.FromException(new InvalidOperationException("waited")).Wait();
                }
                catch (AggregateException)
                {
                }
                break;
            case "await":
                Awaits().Wait();
                break;
            case "canceled":
                Task.FromCanceled(new CancellationToken(true));
                break;
            case "Task.Run":
                Task task = Task.Run(() => throw new FormatException("from Task.Run"));
                ((IAsyncResult)task).AsyncWaitHandle.WaitOne();
                break;
        }
    }

    static async Task Awaits()
    {
        try
        {
            await Task.FromException(new InvalidOperationException("awaited"));
        }
        catch (InvalidOperationException)
        {
        }
    }

    static void Collect()
    {
        for (int i = 0; i < 3; i++)
        {
            GC.Collect();
            GC.WaitForPendingFinalizers();
        }
    }

    static void Main()
    {
        TaskScheduler.UnobservedTaskException += OnUnobserved;
        string[] scenarios = { "unobserved", "two exceptions", "Exception read", "Wait", "await", "canceled", "Task.Run" };
        foreach (string scenario in scenarios)
        {
            s_raised = 0;
            s_last = null;
            Fault(scenario);
            Collect();
            Console.WriteLine(scenario + ": raised " + s_raised + (s_last != null ? ", " + s_last : ""));
        }

        TaskScheduler.UnobservedTaskException -= OnUnobserved;
        s_raised = 0;
        Fault("unobserved");
        Collect();
        Console.WriteLine("after removing the handler: raised " + s_raised);
    }
}

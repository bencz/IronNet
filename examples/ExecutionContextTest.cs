using System;
using System.Collections.Generic;
using System.Globalization;
using System.Threading;
using System.Threading.Tasks;

// ExecutionContext and AsyncLocal<T>: values flow to await continuations, Task.Run, ContinueWith, the thread pool,
// new threads, timers and token callbacks, and not through the Unsafe paths or a suppressed flow; changes made by an
// async method, a task or ExecutionContext.Run do not flow back; Capture, Run, Restore, SuppressFlow, RestoreFlow,
// AsyncFlowControl and the change notifications behave as in .NET.
public static class ExecutionContextTest
{
    private static readonly AsyncLocal<string> s_name = new AsyncLocal<string>();
    private static readonly AsyncLocal<int> s_number = new AsyncLocal<int>();

    private static string Show()
    {
        return (s_name.Value ?? "null") + "/" + s_number.Value;
    }

    private static void Try(string name, Action action)
    {
        try
        {
            action();
            Console.WriteLine(name + ": ok");
        }
        catch (Exception e)
        {
            Console.WriteLine(name + ": " + e.GetType().FullName + ": " + e.Message);
        }
    }

    private static async Task<string> ChangeInside()
    {
        s_name.Value = "inside";
        string before = Show();
        await Task.Delay(1);
        return before + " then " + Show();
    }

    private static async Task AwaitFlow()
    {
        Console.WriteLine("-- await");
        s_name.Value = "outer";
        s_number.Value = 1;
        await Task.Delay(1);
        Console.WriteLine("after Task.Delay: " + Show());
        await Task.Yield();
        Console.WriteLine("after Task.Yield: " + Show());
        await Task.Delay(1).ConfigureAwait(false);
        Console.WriteLine("after ConfigureAwait(false): " + Show());

        Task<string> inner = ChangeInside();
        Console.WriteLine("caller while the method is suspended: " + Show());
        Console.WriteLine("method: " + await inner);
        Console.WriteLine("caller after the method: " + Show());
    }

    private static void Tasks()
    {
        Console.WriteLine("-- tasks and the thread pool");
        s_name.Value = "tasks";
        Console.WriteLine("Task.Run: " + Task.Run(() => Show()).Result);
        Task.Run(() => { s_name.Value = "changed in a task"; }).Wait();
        Console.WriteLine("after a task changed it: " + Show());

        Task<string> continuation = Task.Delay(1).ContinueWith(_ => Show());
        s_name.Value = "after ContinueWith";
        Console.WriteLine("ContinueWith captures at registration: " + continuation.Result);
        s_name.Value = "tasks";

        Task created = new Task(() => Console.WriteLine("Task created with a value, started later: " + Show()));
        s_name.Value = "changed before Start";
        created.Start();
        created.Wait();
        s_name.Value = "tasks";

        using (ManualResetEvent done = new ManualResetEvent(false))
        {
            string seen = null;
            ThreadPool.QueueUserWorkItem(_ => { seen = Show(); done.Set(); });
            done.WaitOne();
            Console.WriteLine("QueueUserWorkItem: " + seen);
            done.Reset();
            ThreadPool.UnsafeQueueUserWorkItem(_ => { seen = Show(); done.Set(); }, null);
            done.WaitOne();
            Console.WriteLine("UnsafeQueueUserWorkItem: " + seen);
        }

        string onThread = null;
        Thread thread = new Thread(() => onThread = Show());
        thread.Start();
        thread.Join();
        Console.WriteLine("new Thread: " + onThread);

        using (ManualResetEvent fired = new ManualResetEvent(false))
        {
            string seen = null;
            using (Timer timer = new Timer(_ => { seen = Show(); fired.Set(); }, null, 1, Timeout.Infinite))
            {
                fired.WaitOne();
            }
            Console.WriteLine("Timer: " + seen);
        }
    }

    private sealed class CountingContext : SynchronizationContext
    {
        public int Sends;

        public override void Send(SendOrPostCallback d, object state)
        {
            Sends++;
            d(state);
        }
    }

    private static void Tokens()
    {
        Console.WriteLine("-- cancellation callbacks");
        CancellationTokenSource source = new CancellationTokenSource();
        s_name.Value = "registered";
        string seen = null;
        source.Token.Register(() => seen = Show());
        string seenWithState = null;
        source.Token.Register(state => seenWithState = (string)state + " " + Show(), "state");

        CountingContext context = new CountingContext();
        SynchronizationContext.SetSynchronizationContext(context);
        bool ranInContext = false;
        source.Token.Register(() => ranInContext = SynchronizationContext.Current == context, true);
        source.Token.Register(state => { }, null, false);
        SynchronizationContext.SetSynchronizationContext(null);

        s_name.Value = "canceling";
        source.Cancel();
        Console.WriteLine("Register(Action): " + seen);
        Console.WriteLine("Register(Action<object>, object): " + seenWithState);
        Console.WriteLine("useSynchronizationContext: " + context.Sends + " send, current in the callback " + ranInContext);
        Console.WriteLine("after Cancel: " + Show());

        string immediate = null;
        source.Token.Register(() => immediate = Show());
        Console.WriteLine("registered after the cancellation runs at once: " + immediate);
        Try("Register(null)", () => source.Token.Register((Action)null));
        Try("Register(null, true)", () => source.Token.Register((Action)null, true));
        Try("Register(null, state, false)", () => CancellationToken.None.Register((Action<object>)null, null, false));
    }

    private static void Suppression()
    {
        Console.WriteLine("-- SuppressFlow");
        s_name.Value = "suppressed";
        Console.WriteLine("IsFlowSuppressed: " + ExecutionContext.IsFlowSuppressed());
        AsyncFlowControl control = ExecutionContext.SuppressFlow();
        Console.WriteLine("IsFlowSuppressed: " + ExecutionContext.IsFlowSuppressed());
        Console.WriteLine("Capture is null: " + (ExecutionContext.Capture() == null));
        Console.WriteLine("value on this thread: " + Show());
        string onPool = null;
        ManualResetEvent poolDone = new ManualResetEvent(false);
        ThreadPool.QueueUserWorkItem(_ => { onPool = Show(); poolDone.Set(); });
        string onThread = null;
        Thread thread = new Thread(() => onThread = Show());
        thread.Start();
        thread.Join();
        AsyncFlowControl second = ExecutionContext.SuppressFlow();
        Console.WriteLine("second SuppressFlow is the default control: " + (second == default(AsyncFlowControl)) + ", equals the first: " + second.Equals(control));
        control.Undo();
        poolDone.WaitOne();
        poolDone.Dispose();
        Console.WriteLine("QueueUserWorkItem while suppressed: " + onPool);
        Console.WriteLine("new Thread while suppressed: " + onThread);
        Console.WriteLine("IsFlowSuppressed after Undo: " + ExecutionContext.IsFlowSuppressed());
        Try("Undo again", () => control.Undo());
        Try("RestoreFlow when not suppressed", () => ExecutionContext.RestoreFlow());

        ExecutionContext.SuppressFlow();
        ExecutionContext.RestoreFlow();
        Console.WriteLine("RestoreFlow: " + ExecutionContext.IsFlowSuppressed());

        using (ExecutionContext.SuppressFlow())
        {
            Console.WriteLine("inside using: " + ExecutionContext.IsFlowSuppressed());
        }
        Console.WriteLine("after using: " + ExecutionContext.IsFlowSuppressed());

        AsyncFlowControl elsewhere = ExecutionContext.SuppressFlow();
        Exception fromOtherThread = null;
        Thread other = new Thread(() =>
        {
            try
            {
                elsewhere.Undo();
            }
            catch (Exception e)
            {
                fromOtherThread = e;
            }
        });
        other.Start();
        other.Join();
        Console.WriteLine("Undo on another thread: " + fromOtherThread.GetType().FullName + ": " + fromOtherThread.Message);
        ExecutionContext.SuppressFlow().Dispose();
        ExecutionContext.RestoreFlow();
        AsyncFlowControl afterChange = ExecutionContext.SuppressFlow();
        ExecutionContext.RestoreFlow();
        Try("Undo after RestoreFlow", () => afterChange.Undo());
        Console.WriteLine("IsFlowSuppressed at the end: " + ExecutionContext.IsFlowSuppressed());
    }

    private static readonly List<string> s_notifications = new List<string>();
    private static Thread s_runThread;

    private static readonly AsyncLocal<string> s_watched = new AsyncLocal<string>(args =>
    {
        lock (s_notifications)
        {
            s_notifications.Add((Thread.CurrentThread == s_runThread ? "this thread" : "other thread") + ": " + (args.PreviousValue ?? "null") + " -> " + (args.CurrentValue ?? "null") + (args.ThreadContextChanged ? " (context)" : ""));
        }
    });

    private static void Run()
    {
        Console.WriteLine("-- Capture, Run and notifications");
        s_runThread = Thread.CurrentThread;
        ExecutionContext empty = null;
        using (ManualResetEvent done = new ManualResetEvent(false))
        {
            ThreadPool.UnsafeQueueUserWorkItem(_ => { empty = ExecutionContext.Capture(); done.Set(); }, null);
            done.WaitOne();
        }
        ExecutionContext.Restore(empty);
        Console.WriteLine("after Restore(default): " + Show());
        Console.WriteLine("Capture twice without values is one instance: " + ReferenceEquals(empty, ExecutionContext.Capture()));
        Console.WriteLine("Thread.ExecutionContext is Capture: " + ReferenceEquals(empty, Thread.CurrentThread.ExecutionContext));
        Console.WriteLine("CreateCopy: " + (empty.CreateCopy() != null));

        s_watched.Value = "first";
        s_name.Value = "run";
        ExecutionContext withValues = ExecutionContext.Capture();
        Console.WriteLine("Capture twice with values is one instance: " + ReferenceEquals(withValues, ExecutionContext.Capture()));
        ExecutionContext.Run(empty, state =>
        {
            Console.WriteLine("Run(empty) " + state + ": " + Show() + " " + (s_watched.Value ?? "null"));
            s_watched.Value = "inside Run";
            s_name.Value = "inside Run";
        }, "state");
        Console.WriteLine("after Run: " + Show() + " " + s_watched.Value);
        s_watched.Value = "second";
        ExecutionContext.Run(withValues, _ => Console.WriteLine("Run(captured): " + Show() + " " + s_watched.Value), null);
        Try("Run(null)", () => ExecutionContext.Run(null, _ => { }, null));
        Try("Restore(null)", () => ExecutionContext.Restore(null));
        try
        {
            ExecutionContext.Run(empty, _ => throw new InvalidOperationException("thrown in Run"), null);
        }
        catch (InvalidOperationException e)
        {
            Console.WriteLine("exception from Run: " + e.Message + ", value restored: " + s_watched.Value);
        }

        ExecutionContext.Restore(empty);
        Console.WriteLine("after Restore(empty): " + Show() + " " + (s_watched.Value ?? "null"));
        ExecutionContext.Restore(withValues);
        Console.WriteLine("after Restore(captured): " + Show() + " " + s_watched.Value);

        s_watched.Value = "for the thread";
        Thread thread = new Thread(() => s_watched.Value = "set on the thread");
        thread.Start();
        thread.Join();
        s_watched.Value = null;
        foreach (string notification in s_notifications)
        {
            Console.WriteLine(notification);
        }

        AsyncLocal<int> number = new AsyncLocal<int>();
        Console.WriteLine("default int: " + number.Value);
        number.Value = 0;
        Console.WriteLine("zero stored: " + number.Value);
        AsyncLocal<string>[] many = new AsyncLocal<string>[20];
        for (int i = 0; i < many.Length; i++)
        {
            many[i] = new AsyncLocal<string>();
            many[i].Value = "v" + i;
        }
        Task<string> manyTask = Task.Run(() => many[0].Value + many[7].Value + many[16].Value + many[19].Value);
        many[19].Value = null;
        many[3].Value = null;
        Console.WriteLine("twenty locals: " + manyTask.Result + ", cleared " + (many[19].Value ?? "null") + " " + (many[3].Value ?? "null") + ", kept " + many[18].Value);
    }

    private static async Task<string> ChangeCulture()
    {
        CultureInfo.CurrentCulture = CultureInfo.InvariantCulture;
        await Task.Yield();
        return 1.5.ToString();
    }

    private static async Task Cultures()
    {
        Console.WriteLine("-- cultures");
        CultureInfo comma = (CultureInfo)CultureInfo.InvariantCulture.Clone();
        comma.NumberFormat.NumberDecimalSeparator = ",";
        CultureInfo.CurrentCulture = comma;
        Console.WriteLine("method that set the invariant culture: " + await ChangeCulture());
        Console.WriteLine("caller keeps its culture: " + 1.5.ToString());
        using (ExecutionContext.SuppressFlow())
        {
            string onThread = null;
            Thread thread = new Thread(() => onThread = 1.5.ToString());
            thread.Start();
            thread.Join();
            Console.WriteLine("new Thread while suppressed: " + onThread);
        }
        CultureInfo.CurrentCulture = CultureInfo.InvariantCulture;
    }

    // The first use of the pool starts its workers: they begin on the default context, not on the starting thread's.
    private static void FirstPoolUse()
    {
        Console.WriteLine("-- first use of the thread pool");
        s_name.Value = "before the first worker";
        string seen = null;
        using (ManualResetEvent done = new ManualResetEvent(false))
        {
            ThreadPool.UnsafeQueueUserWorkItem(_ => { seen = Show(); done.Set(); }, null);
            done.WaitOne();
        }
        Console.WriteLine("UnsafeQueueUserWorkItem on a new worker: " + seen);
        s_name.Value = null;
    }

    // Posts each callback to a new thread started on the default context, so what a callback sees is only what the
    // awaiter or the registration made flow.
    private sealed class NewThreadContext : SynchronizationContext
    {
        public override void Post(SendOrPostCallback d, object state)
        {
            Thread thread = new Thread(() => d(state));
            using (ExecutionContext.SuppressFlow())
            {
                thread.Start();
            }
            thread.Join();
        }

        public override void Send(SendOrPostCallback d, object state)
        {
            Post(d, state);
        }
    }

    private static string Observe(Action<Action> register)
    {
        string seen = null;
        using (ManualResetEvent done = new ManualResetEvent(false))
        {
            register(() => { seen = Show(); done.Set(); });
            done.WaitOne();
        }
        return seen;
    }

    private static async Task<string> AwaitSuppressed()
    {
        await Task.Delay(1);
        return Show();
    }

    private static void Awaiters()
    {
        Console.WriteLine("-- awaiters called directly");
        s_name.Value = "awaiter";
        Task<int> pending = Task.Delay(1).ContinueWith(_ => 1);
        Console.WriteLine("TaskAwaiter.OnCompleted: " + Observe(c => Task.Delay(1).GetAwaiter().OnCompleted(c)));
        Console.WriteLine("TaskAwaiter.UnsafeOnCompleted: " + Observe(c => Task.Delay(1).GetAwaiter().UnsafeOnCompleted(c)));
        Console.WriteLine("TaskAwaiter<T>.UnsafeOnCompleted: " + Observe(c => pending.GetAwaiter().UnsafeOnCompleted(c)));
        Console.WriteLine("ConfiguredTaskAwaiter.OnCompleted: " + Observe(c => Task.Delay(1).ConfigureAwait(false).GetAwaiter().OnCompleted(c)));
        Console.WriteLine("ConfiguredTaskAwaiter.UnsafeOnCompleted: " + Observe(c => Task.Delay(1).ConfigureAwait(false).GetAwaiter().UnsafeOnCompleted(c)));
        Console.WriteLine("ValueTaskAwaiter.OnCompleted: " + Observe(c => new ValueTask(Task.Delay(1)).GetAwaiter().OnCompleted(c)));
        Console.WriteLine("ValueTaskAwaiter.UnsafeOnCompleted: " + Observe(c => new ValueTask(Task.Delay(1)).GetAwaiter().UnsafeOnCompleted(c)));
        Console.WriteLine("YieldAwaiter.OnCompleted: " + Observe(c => Task.Yield().GetAwaiter().OnCompleted(c)));
        Console.WriteLine("YieldAwaiter.UnsafeOnCompleted: " + Observe(c => Task.Yield().GetAwaiter().UnsafeOnCompleted(c)));

        SynchronizationContext.SetSynchronizationContext(new NewThreadContext());
        string posted = Observe(c => Task.Yield().GetAwaiter().OnCompleted(c));
        string postedTask = Observe(c => Task.Delay(1).GetAwaiter().OnCompleted(c));
        SynchronizationContext.SetSynchronizationContext(null);
        Console.WriteLine("YieldAwaiter.OnCompleted posted to a context: " + posted);
        Console.WriteLine("TaskAwaiter.OnCompleted posted to a context: " + postedTask);

        Task<string> suppressed;
        using (ExecutionContext.SuppressFlow())
        {
            suppressed = AwaitSuppressed();
        }
        Console.WriteLine("await under SuppressFlow: " + suppressed.Result);

        using (ManualResetEvent done = new ManualResetEvent(false))
        {
            string seen = null;
            ThreadPool.UnsafeQueueUserWorkItem(_ => { s_name.Value = "left by a work item"; }, null);
            int remaining = 8;
            for (int i = 0; i < 8; i++)
            {
                ThreadPool.UnsafeQueueUserWorkItem(_ =>
                {
                    lock (done)
                    {
                        if (s_name.Value != null)
                        {
                            seen = s_name.Value;
                        }
                        if (--remaining == 0)
                        {
                            done.Set();
                        }
                    }
                }, null);
            }
            done.WaitOne();
            Console.WriteLine("later work items see a value an earlier one set: " + (seen ?? "none"));
        }

        CultureInfo comma = (CultureInfo)CultureInfo.InvariantCulture.Clone();
        comma.NumberFormat.NumberDecimalSeparator = ",";
        string onThread = null;
        Thread thread = new Thread(() => onThread = 1.5.ToString() + " " + Show());
        thread.CurrentCulture = comma;
        thread.Start();
        thread.Join();
        Console.WriteLine("Thread.CurrentCulture set before Start: " + onThread + ", this thread " + 1.5.ToString());

        CancellationTokenSource source = new CancellationTokenSource();
        SynchronizationContext.SetSynchronizationContext(new NewThreadContext());
        CancellationTokenRegistration registration = default(CancellationTokenRegistration);
        string inCallback = null;
        registration = source.Token.Register(() =>
        {
            inCallback = Show();
            registration.Dispose();
        }, true);
        SynchronizationContext.SetSynchronizationContext(null);
        source.Cancel();
        Console.WriteLine("callback sent to another thread disposes its registration: " + inCallback);
        s_name.Value = null;
    }

    public static async Task Main()
    {
        FirstPoolUse();
        await AwaitFlow();
        Tasks();
        Tokens();
        Suppression();
        Run();
        await Cultures();
        Awaiters();
    }
}

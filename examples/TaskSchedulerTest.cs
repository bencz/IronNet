using System;
using System.Collections.Generic;
using System.Threading;
using System.Threading.Tasks;

// TaskScheduler: the default and current schedulers, a custom scheduler that queues tasks until the test runs them
// (Start, TaskFactory, ContinueWith and await on it, HideScheduler, inlining by Wait and RunSynchronously, TryDequeue on
// cancellation, failures of QueueTask and of TryExecuteTaskInline, TryExecuteTask from the wrong scheduler), and
// FromCurrentSynchronizationContext.
class TaskSchedulerTest
{
    sealed class QueueScheduler : TaskScheduler
    {
        private readonly List<Task> _queue = new List<Task>();
        public bool AllowInline;
        public bool LieAboutInlining;
        public bool FailQueue;
        public int InlineCalls;
        public bool LastInlineWasPreviouslyQueued;

        protected override void QueueTask(Task task)
        {
            if (FailQueue)
            {
                throw new InvalidOperationException("queue refused");
            }

            _queue.Add(task);
        }

        protected override bool TryExecuteTaskInline(Task task, bool taskWasPreviouslyQueued)
        {
            InlineCalls++;
            LastInlineWasPreviouslyQueued = taskWasPreviouslyQueued;
            if (LieAboutInlining)
            {
                return true;
            }
            if (!AllowInline)
            {
                return false;
            }
            if (taskWasPreviouslyQueued)
            {
                _queue.Remove(task);
            }

            return TryExecuteTask(task);
        }

        protected override bool TryDequeue(Task task)
        {
            return _queue.Remove(task);
        }

        protected override IEnumerable<Task> GetScheduledTasks()
        {
            return _queue.ToArray();
        }

        public override int MaximumConcurrencyLevel => 3;

        public int Count => _queue.Count;

        public int ScheduledCount()
        {
            int count = 0;
            foreach (Task task in GetScheduledTasks())
            {
                count++;
            }

            return count;
        }

        public int RunAll()
        {
            int ran = 0;
            while (_queue.Count > 0)
            {
                Task task = _queue[0];
                _queue.RemoveAt(0);
                if (TryExecuteTask(task))
                {
                    ran++;
                }
            }

            return ran;
        }

        public bool Execute(Task task)
        {
            return TryExecuteTask(task);
        }
    }

    sealed class QueueContext : SynchronizationContext
    {
        private readonly Queue<KeyValuePair<SendOrPostCallback, object>> _posts = new Queue<KeyValuePair<SendOrPostCallback, object>>();

        public override void Post(SendOrPostCallback d, object state)
        {
            _posts.Enqueue(new KeyValuePair<SendOrPostCallback, object>(d, state));
        }

        public int Pump()
        {
            int count = 0;
            while (_posts.Count > 0)
            {
                KeyValuePair<SendOrPostCallback, object> post = _posts.Dequeue();
                post.Key(post.Value);
                count++;
            }

            return count;
        }
    }

    static void Print(string name, Exception exception)
    {
        Console.WriteLine(name + ": " + exception.GetType().Name + ": " + exception.Message);
        if (exception.InnerException != null)
        {
            Console.WriteLine("  inner " + exception.InnerException.GetType().Name + ": " + exception.InnerException.Message);
        }
    }

    static void Defaults()
    {
        Console.WriteLine("-- defaults");
        Console.WriteLine("Default is not null: " + (TaskScheduler.Default != null));
        Console.WriteLine("Current is Default outside a task: " + (TaskScheduler.Current == TaskScheduler.Default));
        Console.WriteLine("Default.MaximumConcurrencyLevel: " + TaskScheduler.Default.MaximumConcurrencyLevel);
        Console.WriteLine("Default.Id positive and stable: " + (TaskScheduler.Default.Id > 0 && TaskScheduler.Default.Id == TaskScheduler.Default.Id));

        QueueScheduler a = new QueueScheduler();
        QueueScheduler b = new QueueScheduler();
        Console.WriteLine("custom ids distinct: " + (a.Id != b.Id && a.Id != TaskScheduler.Default.Id && a.Id == a.Id));
        Console.WriteLine("custom MaximumConcurrencyLevel: " + a.MaximumConcurrencyLevel);
        Console.WriteLine("Task.CurrentId outside a task: " + (Task.CurrentId == null));

        Task<bool> onDefault = Task.Run(() => TaskScheduler.Current == TaskScheduler.Default);
        Console.WriteLine("Current inside Task.Run is Default: " + onDefault.Result);
    }

    static void StartOnCustom()
    {
        Console.WriteLine("-- Start on a custom scheduler");
        QueueScheduler scheduler = new QueueScheduler();
        Task task = null;
        task = new Task(() =>
        {
            Console.WriteLine("ran; Current is the scheduler: " + (TaskScheduler.Current == scheduler) + ", CurrentId is the task: " + (Task.CurrentId == task.Id));
        });
        Console.WriteLine("status before Start: " + task.Status);
        task.Start(scheduler);
        Console.WriteLine("status after Start: " + task.Status + ", queued " + scheduler.Count + ", scheduled " + scheduler.ScheduledCount());
        Console.WriteLine("ran " + scheduler.RunAll() + ", status " + task.Status);
        Console.WriteLine("TryExecuteTask again: " + scheduler.Execute(task));

        Task other = new Task(() => { });
        other.Start(scheduler);
        try
        {
            new QueueScheduler().Execute(other);
        }
        catch (InvalidOperationException exception)
        {
            Print("TryExecuteTask from another scheduler", exception);
        }
        scheduler.RunAll();

        try
        {
            task.Start(scheduler);
        }
        catch (InvalidOperationException exception)
        {
            Print("Start of a completed task", exception);
        }

        Task twice = new Task(() => { });
        twice.Start(scheduler);
        try
        {
            twice.Start(scheduler);
        }
        catch (InvalidOperationException exception)
        {
            Print("Start twice", exception);
        }
        scheduler.RunAll();

        try
        {
            new Task(() => { }).Start(null);
        }
        catch (ArgumentNullException exception)
        {
            Console.WriteLine("Start(null): " + exception.ParamName);
        }
    }

    static void FactoryAndContinuations()
    {
        Console.WriteLine("-- factory, children and continuations");
        QueueScheduler scheduler = new QueueScheduler();
        TaskFactory factory = new TaskFactory(scheduler);
        Console.WriteLine("factory.Scheduler is the scheduler: " + (factory.Scheduler == scheduler));

        Task outer = factory.StartNew(() =>
        {
            Console.WriteLine("outer runs on the scheduler: " + (TaskScheduler.Current == scheduler));
            Task.Factory.StartNew(() => Console.WriteLine("inner from Task.Factory runs on the scheduler: " + (TaskScheduler.Current == scheduler)));
            Task.CompletedTask.ContinueWith(t => Console.WriteLine("continuation of a completed task runs on the scheduler: " + (TaskScheduler.Current == scheduler)));
            Task.Factory.StartNew(() => Console.WriteLine("HideScheduler child queued to the scheduler sees Default: " + (TaskScheduler.Current == TaskScheduler.Default)), TaskCreationOptions.HideScheduler);
        });
        Console.WriteLine("queued before running: " + scheduler.Count);
        Console.WriteLine("ran " + scheduler.RunAll() + " tasks");
        Console.WriteLine("outer status: " + outer.Status);

        Task hidden = factory.StartNew(() =>
        {
            Console.WriteLine("HideScheduler task sees Default: " + (TaskScheduler.Current == TaskScheduler.Default));
            Task.Factory.StartNew(() => { }).Wait();
        }, TaskCreationOptions.HideScheduler);
        Console.WriteLine("ran " + scheduler.RunAll() + " tasks, hidden status " + hidden.Status);

        Task antecedent = new Task(() => { });
        Task continuation = antecedent.ContinueWith(t => Console.WriteLine("ContinueWith(scheduler) runs on it: " + (TaskScheduler.Current == scheduler)), scheduler);
        antecedent.RunSynchronously();
        Console.WriteLine("continuation queued: " + scheduler.Count + ", status " + continuation.Status);
        scheduler.RunAll();
        Console.WriteLine("continuation status: " + continuation.Status);
    }

    static void Inlining()
    {
        Console.WriteLine("-- inlining");
        QueueScheduler scheduler = new QueueScheduler();
        Task refused = new Task(() => Console.WriteLine("refused task ran"));
        refused.Start(scheduler);
        Console.WriteLine("Wait(20) with inlining refused: " + refused.Wait(20) + ", inline calls " + scheduler.InlineCalls);
        Console.WriteLine("Wait() asks to inline: " + (scheduler.InlineCalls == 0));
        scheduler.RunAll();

        scheduler.AllowInline = true;
        scheduler.InlineCalls = 0;
        Task inlined = new Task(() => Console.WriteLine("inlined by Wait"));
        inlined.Start(scheduler);
        inlined.Wait();
        Console.WriteLine("Wait inlined: calls " + scheduler.InlineCalls + ", previously queued " + scheduler.LastInlineWasPreviouslyQueued + ", queued " + scheduler.Count);

        scheduler.InlineCalls = 0;
        Task synchronous = new Task(() => Console.WriteLine("run synchronously, Current is the scheduler: " + (TaskScheduler.Current == scheduler)));
        synchronous.RunSynchronously(scheduler);
        Console.WriteLine("RunSynchronously: calls " + scheduler.InlineCalls + ", previously queued " + scheduler.LastInlineWasPreviouslyQueued + ", status " + synchronous.Status);

        Task defaultSynchronous = new Task(() => Console.WriteLine("RunSynchronously() on Default runs on this thread"));
        defaultSynchronous.RunSynchronously();
        Console.WriteLine("status " + defaultSynchronous.Status);

        scheduler.LieAboutInlining = true;
        Task lied = new Task(() => Console.WriteLine("lied task ran"));
        try
        {
            lied.RunSynchronously(scheduler);
        }
        catch (TaskSchedulerException exception)
        {
            Print("RunSynchronously with a scheduler that claims to inline", exception);
        }
        Console.WriteLine("lied status: " + lied.Status);
        Console.WriteLine("lied exception: " + lied.Exception.InnerException.GetType().Name);

        try
        {
            new Task(() => { }).RunSynchronously(null);
        }
        catch (ArgumentNullException exception)
        {
            Console.WriteLine("RunSynchronously(null): " + exception.ParamName);
        }
    }

    static void Failures()
    {
        Console.WriteLine("-- failures and cancellation");
        QueueScheduler scheduler = new QueueScheduler();
        scheduler.FailQueue = true;
        Task task = new Task(() => { });
        try
        {
            task.Start(scheduler);
        }
        catch (TaskSchedulerException exception)
        {
            Print("Start with a failing QueueTask", exception);
        }
        Console.WriteLine("status " + task.Status + ", exception " + task.Exception.InnerException.GetType().Name);

        Task<int> started = null;
        try
        {
            started = new TaskFactory(scheduler).StartNew(() => 1);
        }
        catch (TaskSchedulerException exception)
        {
            Print("StartNew with a failing QueueTask", exception);
        }
        Console.WriteLine("StartNew returned: " + (started != null));
        scheduler.FailQueue = false;

        CancellationTokenSource source = new CancellationTokenSource();
        Task cancelable = new Task(() => Console.WriteLine("canceled task ran"), source.Token);
        cancelable.Start(scheduler);
        Console.WriteLine("queued " + scheduler.Count);
        source.Cancel();
        Console.WriteLine("after Cancel: status " + cancelable.Status + ", queued " + scheduler.Count);
        Console.WriteLine("ran " + scheduler.RunAll());

        CancellationTokenSource early = new CancellationTokenSource();
        early.Cancel();
        Task precanceled = new Task(() => { }, early.Token);
        Console.WriteLine("created with a canceled token: " + precanceled.Status);
        try
        {
            precanceled.Start(scheduler);
        }
        catch (InvalidOperationException exception)
        {
            Print("Start of a canceled task", exception);
        }
    }

    static async Task AwaitOnScheduler(QueueScheduler scheduler, TaskCompletionSource<int> first, TaskCompletionSource<int> second)
    {
        Console.WriteLine("async start on the scheduler: " + (TaskScheduler.Current == scheduler));
        await first.Task;
        Console.WriteLine("after await, on the scheduler: " + (TaskScheduler.Current == scheduler));
        await second.Task.ConfigureAwait(false);
        Console.WriteLine("after ConfigureAwait(false), Current is Default: " + (TaskScheduler.Current == TaskScheduler.Default) + ", CurrentId null: " + (Task.CurrentId == null));
    }

    static void Await()
    {
        Console.WriteLine("-- await on a custom scheduler");
        QueueScheduler scheduler = new QueueScheduler();
        TaskCompletionSource<int> first = new TaskCompletionSource<int>();
        TaskCompletionSource<int> second = new TaskCompletionSource<int>();
        Task<Task> outer = new TaskFactory(scheduler).StartNew(() => AwaitOnScheduler(scheduler, first, second));
        Console.WriteLine("ran " + scheduler.RunAll());
        Console.WriteLine("SetResult(first)");
        first.SetResult(1);
        Console.WriteLine("queued after SetResult: " + scheduler.Count);
        Console.WriteLine("ran " + scheduler.RunAll());
        Console.WriteLine("SetResult(second)");
        second.SetResult(2);
        Console.WriteLine("after SetResult(second), queued " + scheduler.Count + ", inner status " + outer.Result.Status);

        Task<int> yielded = new TaskFactory(scheduler).StartNew(async () =>
        {
            await Task.Yield();
            return TaskScheduler.Current == scheduler ? 1 : 0;
        }).Unwrap();
        int rounds = 0;
        while (!yielded.IsCompleted && rounds < 10)
        {
            scheduler.RunAll();
            rounds++;
        }
        Console.WriteLine("Task.Yield resumes on the scheduler: " + yielded.Result);
    }

    static void SynchronizationContextScheduler()
    {
        Console.WriteLine("-- FromCurrentSynchronizationContext");
        try
        {
            TaskScheduler.FromCurrentSynchronizationContext();
        }
        catch (InvalidOperationException exception)
        {
            Print("without a context", exception);
        }

        SynchronizationContext previous = SynchronizationContext.Current;
        QueueContext context = new QueueContext();
        SynchronizationContext.SetSynchronizationContext(context);
        TaskScheduler scheduler = TaskScheduler.FromCurrentSynchronizationContext();
        Console.WriteLine("MaximumConcurrencyLevel: " + scheduler.MaximumConcurrencyLevel);
        Console.WriteLine("Id distinct from Default: " + (scheduler.Id != TaskScheduler.Default.Id));

        Task task = new Task(() => Console.WriteLine("posted task ran, Current is the scheduler: " + (TaskScheduler.Current == scheduler)));
        task.Start(scheduler);
        Console.WriteLine("status before pumping: " + task.Status);
        Console.WriteLine("pumped " + context.Pump() + ", status " + task.Status);

        Task inline = new Task(() => Console.WriteLine("RunSynchronously on the context scheduler runs inline"));
        inline.RunSynchronously(scheduler);
        Console.WriteLine("pumped " + context.Pump() + ", status " + inline.Status);

        Task continuation = Task.CompletedTask.ContinueWith(t => Console.WriteLine("continuation posted to the context"), scheduler);
        Console.WriteLine("pumped " + context.Pump() + ", status " + continuation.Status);

        SynchronizationContext.SetSynchronizationContext(previous);
    }

    static void Main()
    {
        Defaults();
        StartOnCustom();
        FactoryAndContinuations();
        Inlining();
        Failures();
        Await();
        SynchronizationContextScheduler();
    }
}

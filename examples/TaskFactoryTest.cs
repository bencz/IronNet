using System;
using System.Threading;
using System.Threading.Tasks;

// TaskFactory and TaskFactory<TResult>: constructors, properties and option validation, the StartNew overloads, the
// FromAsync overloads over a Begin/End pair that completes synchronously or later and over an IAsyncResult, how an End
// method's exception or OperationCanceledException completes the task, and ContinueWhenAll and ContinueWhenAny.
class TaskFactoryTest
{
    // An IAsyncResult that completes synchronously or from a thread-pool work item.
    sealed class Operation : IAsyncResult
    {
        private readonly ManualResetEvent _event = new ManualResetEvent(false);
        private readonly AsyncCallback _callback;
        public readonly string Value;
        public readonly Exception Failure;
        private volatile bool _completed;

        public Operation(AsyncCallback callback, object state, string value, Exception failure, bool synchronously)
        {
            _callback = callback;
            AsyncState = state;
            Value = value;
            Failure = failure;
            CompletedSynchronously = synchronously;
            if (synchronously)
            {
                Complete();
            }
            else
            {
                ThreadPool.QueueUserWorkItem(_ => Complete());
            }
        }

        private void Complete()
        {
            _completed = true;
            _event.Set();
            _callback?.Invoke(this);
        }

        public object AsyncState { get; }
        public WaitHandle AsyncWaitHandle => _event;
        public bool CompletedSynchronously { get; }
        public bool IsCompleted => _completed;
    }

    static bool Synchronously;
    static Exception Failure;

    static IAsyncResult Begin(AsyncCallback callback, object state)
    {
        return new Operation(callback, state, "0 args", Failure, Synchronously);
    }

    static IAsyncResult Begin1(int a, AsyncCallback callback, object state)
    {
        return new Operation(callback, state, "1 arg " + a, Failure, Synchronously);
    }

    static IAsyncResult Begin2(int a, string b, AsyncCallback callback, object state)
    {
        return new Operation(callback, state, "2 args " + a + b, Failure, Synchronously);
    }

    static IAsyncResult Begin3(int a, string b, char c, AsyncCallback callback, object state)
    {
        return new Operation(callback, state, "3 args " + a + b + c, Failure, Synchronously);
    }

    static string Results = "";

    static string End(IAsyncResult result)
    {
        Operation operation = (Operation)result;
        if (!operation.IsCompleted)
        {
            operation.AsyncWaitHandle.WaitOne();
        }
        if (operation.Failure != null)
        {
            throw operation.Failure;
        }

        return operation.Value;
    }

    static void EndAction(IAsyncResult result)
    {
        string value = End(result);
        lock (typeof(TaskFactoryTest))
        {
            Results += "[" + value + "]";
        }
    }

    static void Show(string name, Task task)
    {
        try
        {
            task.Wait();
        }
        catch (AggregateException)
        {
        }

        string text = name + ": " + task.Status;
        if (task is Task<string> withResult && task.Status == TaskStatus.RanToCompletion)
        {
            text += " = " + withResult.Result;
        }
        if (task.IsFaulted)
        {
            text += " " + task.Exception.InnerException.GetType().Name + " " + task.Exception.InnerException.Message;
        }
        if (task.AsyncState != null)
        {
            text += " state " + task.AsyncState;
        }

        Console.WriteLine(text + ", options " + task.CreationOptions);
    }

    static void Constructors()
    {
        Console.WriteLine("-- constructors");
        TaskFactory plain = new TaskFactory();
        Console.WriteLine("default: " + plain.CancellationToken.CanBeCanceled + " " + (plain.Scheduler == null) + " " + plain.CreationOptions + " " + plain.ContinuationOptions);
        CancellationTokenSource cts = new CancellationTokenSource();
        Console.WriteLine("token: " + (new TaskFactory(cts.Token).CancellationToken == cts.Token));
        Console.WriteLine("scheduler: " + (new TaskFactory(TaskScheduler.Default).Scheduler == TaskScheduler.Default));
        TaskFactory options = new TaskFactory(TaskCreationOptions.LongRunning | TaskCreationOptions.PreferFairness, TaskContinuationOptions.ExecuteSynchronously);
        Console.WriteLine("options: " + options.CreationOptions + " / " + options.ContinuationOptions);
        TaskFactory<int> all = new TaskFactory<int>(cts.Token, TaskCreationOptions.DenyChildAttach, TaskContinuationOptions.LazyCancellation, null);
        Console.WriteLine("TaskFactory<int>: " + all.CreationOptions + " / " + all.ContinuationOptions + " " + (all.Scheduler == null) + " " + (all.CancellationToken == cts.Token));
        Console.WriteLine("Task.Factory options: " + Task.Factory.CreationOptions + " " + (Task.Factory.Scheduler == null));
        Console.WriteLine("Task<int>.Factory is the same instance: " + (Task<int>.Factory == Task<int>.Factory) + ", Task.Factory too: " + (Task.Factory == Task.Factory));

        TaskContinuationOptions[] badContinuations =
        {
            TaskContinuationOptions.NotOnFaulted,
            TaskContinuationOptions.OnlyOnRanToCompletion,
            TaskContinuationOptions.ExecuteSynchronously | TaskContinuationOptions.LongRunning,
            TaskContinuationOptions.RunContinuationsAsynchronously,
        };
        foreach (TaskContinuationOptions bad in badContinuations)
        {
            try
            {
                new TaskFactory(TaskCreationOptions.None, bad);
                Console.WriteLine(bad + ": accepted");
            }
            catch (ArgumentOutOfRangeException exception)
            {
                Console.WriteLine(bad + ": " + exception.Message);
            }
        }
        try
        {
            new TaskFactory<int>((TaskCreationOptions)0x1000, TaskContinuationOptions.None);
        }
        catch (ArgumentOutOfRangeException exception)
        {
            Console.WriteLine("creation 0x1000: " + exception.Message);
        }
        Console.WriteLine("RunContinuationsAsynchronously creation: " + new TaskFactory(TaskCreationOptions.RunContinuationsAsynchronously, TaskContinuationOptions.None).CreationOptions);
    }

    static void StartNew()
    {
        Console.WriteLine("-- StartNew");
        TaskFactory f = new TaskFactory(TaskCreationOptions.PreferFairness, TaskContinuationOptions.None);
        CancellationToken none = CancellationToken.None;
        TaskScheduler s = TaskScheduler.Default;
        const TaskCreationOptions Deny = TaskCreationOptions.DenyChildAttach;
        Show("Action", f.StartNew(() => { }));
        Show("Action, token", f.StartNew(() => { }, none));
        Show("Action, options", f.StartNew(() => { }, Deny));
        Show("Action, all", f.StartNew(() => { }, none, Deny, s));
        Show("Action state", f.StartNew(o => { }, "a"));
        Show("Action state, token", f.StartNew(o => { }, "b", none));
        Show("Action state, options", f.StartNew(o => { }, "c", Deny));
        Show("Action state, all", f.StartNew(o => { }, "d", none, Deny, s));
        Show("Func", f.StartNew(() => "1"));
        Show("Func, token", f.StartNew(() => "2", none));
        Show("Func, options", f.StartNew(() => "3", Deny));
        Show("Func, all", f.StartNew(() => "4", none, Deny, s));
        Show("Func state", f.StartNew(o => "x" + o, "e"));
        Show("Func state, token", f.StartNew(o => "x" + o, "f", none));
        Show("Func state, options", f.StartNew(o => "x" + o, "g", Deny));
        Show("Func state, all", f.StartNew(o => "x" + o, "h", none, Deny, s));

        TaskFactory<string> g = new TaskFactory<string>();
        Show("TaskFactory<string> Func", g.StartNew(() => "5"));
        Show("TaskFactory<string> Func, token", g.StartNew(() => "6", none));
        Show("TaskFactory<string> Func, options", g.StartNew(() => "7", TaskCreationOptions.LongRunning));
        Show("TaskFactory<string> Func, all", g.StartNew(() => "8", none, Deny, s));
        Show("TaskFactory<string> Func state", g.StartNew(o => "y" + o, "i"));
        Show("TaskFactory<string> Func state, token", g.StartNew(o => "y" + o, "j", none));
        Show("TaskFactory<string> Func state, options", g.StartNew(o => "y" + o, "k", Deny));
        Show("TaskFactory<string> Func state, all", g.StartNew(o => "y" + o, "l", none, Deny, s));

        CancellationTokenSource canceled = new CancellationTokenSource();
        canceled.Cancel();
        Show("StartNew with a canceled token", f.StartNew(() => Console.WriteLine("must not run"), canceled.Token));
        Show("StartNew of a throwing action", f.StartNew(() => throw new FormatException("thrown")));
        try
        {
            f.StartNew((Action)null);
        }
        catch (ArgumentNullException exception)
        {
            Console.WriteLine("StartNew(null): " + exception.ParamName);
        }
        try
        {
            f.StartNew(() => 1, none, Deny, null);
        }
        catch (ArgumentNullException exception)
        {
            Console.WriteLine("StartNew(scheduler null): " + exception.ParamName);
        }
        try
        {
            f.StartNew(() => { }, (TaskCreationOptions)0x100);
        }
        catch (ArgumentOutOfRangeException exception)
        {
            Console.WriteLine("StartNew(0x100): " + exception.ParamName);
        }
        Task<string> inner = f.StartNew(() => TaskScheduler.Current == TaskScheduler.Default ? "Default" : "other");
        Console.WriteLine("scheduler of a factory without one: " + inner.Result);
    }

    static void FromAsync()
    {
        Console.WriteLine("-- FromAsync");
        TaskFactory f = Task.Factory;
        TaskFactory<string> g = Task<string>.Factory;
        foreach (bool synchronously in new[] { true, false })
        {
            Synchronously = synchronously;
            Console.WriteLine("completes synchronously: " + synchronously);
            Results = "";
            Show("Action 0", f.FromAsync(Begin, EndAction, "s0"));
            Show("Action 0, options", f.FromAsync(Begin, EndAction, "s0", TaskCreationOptions.AttachedToParent));
            Show("Action 1", f.FromAsync(Begin1, EndAction, 1, "s1"));
            Show("Action 1, options", f.FromAsync(Begin1, EndAction, 1, "s1", TaskCreationOptions.None));
            Show("Action 2", f.FromAsync(Begin2, EndAction, 1, "b", "s2"));
            Show("Action 2, options", f.FromAsync(Begin2, EndAction, 1, "b", "s2", TaskCreationOptions.None));
            Show("Action 3", f.FromAsync(Begin3, EndAction, 1, "b", 'c', "s3"));
            Show("Action 3, options", f.FromAsync(Begin3, EndAction, 1, "b", 'c', "s3", TaskCreationOptions.None));
            Console.WriteLine("end actions ran: " + Results);
            Show("Func 0", f.FromAsync(Begin, End, "t0"));
            Show("Func 0, options", f.FromAsync(Begin, End, "t0", TaskCreationOptions.None));
            Show("Func 1", f.FromAsync(Begin1, End, 2, "t1"));
            Show("Func 1, options", f.FromAsync(Begin1, End, 2, "t1", TaskCreationOptions.None));
            Show("Func 2", f.FromAsync(Begin2, End, 2, "c", "t2"));
            Show("Func 2, options", f.FromAsync(Begin2, End, 2, "c", "t2", TaskCreationOptions.None));
            Show("Func 3", f.FromAsync(Begin3, End, 2, "c", 'd', "t3"));
            Show("Func 3, options", f.FromAsync(Begin3, End, 2, "c", 'd', "t3", TaskCreationOptions.None));
            Show("TaskFactory<string> 0", g.FromAsync(Begin, End, "u0"));
            Show("TaskFactory<string> 0, options", g.FromAsync(Begin, End, "u0", TaskCreationOptions.None));
            Show("TaskFactory<string> 1", g.FromAsync(Begin1, End, 3, "u1"));
            Show("TaskFactory<string> 1, options", g.FromAsync(Begin1, End, 3, "u1", TaskCreationOptions.None));
            Show("TaskFactory<string> 2", g.FromAsync(Begin2, End, 3, "d", "u2"));
            Show("TaskFactory<string> 2, options", g.FromAsync(Begin2, End, 3, "d", "u2", TaskCreationOptions.None));
            Show("TaskFactory<string> 3", g.FromAsync(Begin3, End, 3, "d", 'e', "u3"));
            Show("TaskFactory<string> 3, options", g.FromAsync(Begin3, End, 3, "d", 'e', "u3", TaskCreationOptions.None));

            Failure = new InvalidOperationException("end failed");
            Show("End throws", f.FromAsync(Begin, End, null));
            Failure = new OperationCanceledException("end canceled");
            Show("End throws OperationCanceledException", g.FromAsync(Begin, End, null));
            Failure = null;

            Results = "";
            IAsyncResult started = Begin(null, "v");
            Show("IAsyncResult, Action", f.FromAsync(started, EndAction));
            Show("IAsyncResult, Action, options", f.FromAsync(Begin(null, null), EndAction, TaskCreationOptions.None));
            Show("IAsyncResult, Action, scheduler", f.FromAsync(Begin(null, null), EndAction, TaskCreationOptions.None, TaskScheduler.Default));
            Console.WriteLine("end actions ran: " + Results);
            Show("IAsyncResult, Func", f.FromAsync(Begin(null, null), End));
            Show("IAsyncResult, Func, options", f.FromAsync(Begin(null, null), End, TaskCreationOptions.None));
            Show("IAsyncResult, Func, scheduler", f.FromAsync(Begin(null, null), End, TaskCreationOptions.None, TaskScheduler.Default));
            Show("TaskFactory<string> IAsyncResult", g.FromAsync(Begin(null, null), End));
            Show("TaskFactory<string> IAsyncResult, options", g.FromAsync(Begin(null, null), End, TaskCreationOptions.None));
            Show("TaskFactory<string> IAsyncResult, scheduler", g.FromAsync(Begin(null, null), End, TaskCreationOptions.None, TaskScheduler.Default));
        }

        try
        {
            f.FromAsync((asyncCallback, state) => throw new FormatException("begin failed"), EndAction, null);
        }
        catch (FormatException exception)
        {
            Console.WriteLine("Begin throws: " + exception.Message);
        }

        TaskCreationOptions[] invalid = { TaskCreationOptions.LongRunning, TaskCreationOptions.PreferFairness, TaskCreationOptions.RunContinuationsAsynchronously, TaskCreationOptions.DenyChildAttach, TaskCreationOptions.HideScheduler };
        foreach (TaskCreationOptions option in invalid)
        {
            try
            {
                f.FromAsync(Begin, EndAction, null, option);
            }
            catch (ArgumentOutOfRangeException exception)
            {
                Console.WriteLine("Begin/End " + option + ": " + exception.Message);
            }
            try
            {
                Show("IAsyncResult " + option, f.FromAsync(Begin(null, null), EndAction, option));
            }
            catch (ArgumentOutOfRangeException exception)
            {
                Console.WriteLine("IAsyncResult " + option + ": " + exception.Message);
            }
        }

        try
        {
            f.FromAsync(Begin, (Action<IAsyncResult>)null, null);
        }
        catch (ArgumentNullException exception)
        {
            Console.WriteLine("null end: " + exception.ParamName);
        }
        try
        {
            f.FromAsync(Begin1, (Func<IAsyncResult, string>)null, 1, null);
        }
        catch (ArgumentNullException exception)
        {
            Console.WriteLine("null end, 1 arg: " + exception.ParamName);
        }
        try
        {
            f.FromAsync(null, EndAction, null);
        }
        catch (ArgumentNullException exception)
        {
            Console.WriteLine("null begin: " + exception.ParamName);
        }
        try
        {
            f.FromAsync((IAsyncResult)null, EndAction);
        }
        catch (ArgumentNullException exception)
        {
            Console.WriteLine("null IAsyncResult: " + exception.ParamName);
        }
        try
        {
            f.FromAsync(Begin(null, null), EndAction, TaskCreationOptions.None, null);
        }
        catch (ArgumentNullException exception)
        {
            Console.WriteLine("null scheduler: " + exception.ParamName);
        }
    }

    static void Continuations()
    {
        Console.WriteLine("-- ContinueWhenAll and ContinueWhenAny");
        TaskFactory f = Task.Factory;
        TaskFactory<string> g = Task<string>.Factory;
        CancellationToken none = CancellationToken.None;
        TaskScheduler s = TaskScheduler.Default;
        const TaskContinuationOptions Sync = TaskContinuationOptions.ExecuteSynchronously;
        Task[] tasks = { Task.Delay(5), Task.CompletedTask, Task.FromException(new FormatException("x")) };
        Task<int>[] results = { Task.FromResult(1), Task.Run(() => 2), Task.FromResult(3) };
        Func<Task[], string> count = all => "all " + all.Length + " " + all[2].Status;
        Func<Task<int>[], string> sum = all => "sum " + (all[0].Result + all[1].Result + all[2].Result);

        Show("All Action", f.ContinueWhenAll(tasks, all => { }));
        Show("All Action, token", f.ContinueWhenAll(tasks, all => { }, none));
        Show("All Action, options", f.ContinueWhenAll(tasks, all => { }, Sync));
        Show("All Action, all", f.ContinueWhenAll(tasks, all => { }, none, Sync, s));
        Show("All Action<T>", f.ContinueWhenAll(results, all => { }));
        Show("All Action<T>, token", f.ContinueWhenAll(results, all => { }, none));
        Show("All Action<T>, options", f.ContinueWhenAll(results, all => { }, Sync));
        Show("All Action<T>, all", f.ContinueWhenAll(results, all => { }, none, Sync, s));
        Show("All Func", f.ContinueWhenAll(tasks, count));
        Show("All Func, token", f.ContinueWhenAll(tasks, count, none));
        Show("All Func, options", f.ContinueWhenAll(tasks, count, Sync));
        Show("All Func, all", f.ContinueWhenAll(tasks, count, none, Sync, s));
        Show("All Func<T>", f.ContinueWhenAll(results, sum));
        Show("All Func<T>, token", f.ContinueWhenAll(results, sum, none));
        Show("All Func<T>, options", f.ContinueWhenAll(results, sum, Sync));
        Show("All Func<T>, all", f.ContinueWhenAll(results, sum, none, Sync, s));
        Show("TaskFactory<string> All", g.ContinueWhenAll(tasks, count));
        Show("TaskFactory<string> All, token", g.ContinueWhenAll(tasks, count, none));
        Show("TaskFactory<string> All, options", g.ContinueWhenAll(tasks, count, Sync));
        Show("TaskFactory<string> All, all", g.ContinueWhenAll(tasks, count, none, Sync, s));
        Show("TaskFactory<string> All<T>", g.ContinueWhenAll(results, sum));
        Show("TaskFactory<string> All<T>, token", g.ContinueWhenAll(results, sum, none));
        Show("TaskFactory<string> All<T>, options", g.ContinueWhenAll(results, sum, Sync));
        Show("TaskFactory<string> All<T>, all", g.ContinueWhenAll(results, sum, none, Sync, s));

        Task[] one = { Task.CompletedTask, new TaskCompletionSource<int>().Task };
        Task<int>[] oneResult = { new TaskCompletionSource<int>().Task, Task.FromResult(9) };
        Func<Task, string> first = t => "first " + t.Status;
        Func<Task<int>, string> firstResult = t => "first " + t.Result;
        Show("Any Action", f.ContinueWhenAny(one, t => { }));
        Show("Any Action, token", f.ContinueWhenAny(one, t => { }, none));
        Show("Any Action, options", f.ContinueWhenAny(one, t => { }, Sync));
        Show("Any Action, all", f.ContinueWhenAny(one, t => { }, none, Sync, s));
        Show("Any Action<T>", f.ContinueWhenAny(oneResult, t => { }));
        Show("Any Action<T>, token", f.ContinueWhenAny(oneResult, t => { }, none));
        Show("Any Action<T>, options", f.ContinueWhenAny(oneResult, t => { }, Sync));
        Show("Any Action<T>, all", f.ContinueWhenAny(oneResult, t => { }, none, Sync, s));
        Show("Any Func", f.ContinueWhenAny(one, first));
        Show("Any Func, token", f.ContinueWhenAny(one, first, none));
        Show("Any Func, options", f.ContinueWhenAny(one, first, Sync));
        Show("Any Func, all", f.ContinueWhenAny(one, first, none, Sync, s));
        Show("Any Func<T>", f.ContinueWhenAny(oneResult, firstResult));
        Show("Any Func<T>, token", f.ContinueWhenAny(oneResult, firstResult, none));
        Show("Any Func<T>, options", f.ContinueWhenAny(oneResult, firstResult, Sync));
        Show("Any Func<T>, all", f.ContinueWhenAny(oneResult, firstResult, none, Sync, s));
        Show("TaskFactory<string> Any", g.ContinueWhenAny(one, first));
        Show("TaskFactory<string> Any, token", g.ContinueWhenAny(one, first, none));
        Show("TaskFactory<string> Any, options", g.ContinueWhenAny(one, first, Sync));
        Show("TaskFactory<string> Any, all", g.ContinueWhenAny(one, first, none, Sync, s));
        Show("TaskFactory<string> Any<T>", g.ContinueWhenAny(oneResult, firstResult));
        Show("TaskFactory<string> Any<T>, token", g.ContinueWhenAny(oneResult, firstResult, none));
        Show("TaskFactory<string> Any<T>, options", g.ContinueWhenAny(oneResult, firstResult, Sync));
        Show("TaskFactory<string> Any<T>, all", g.ContinueWhenAny(oneResult, firstResult, none, Sync, s));

        TaskCompletionSource<int> pending = new TaskCompletionSource<int>();
        Task waiting = f.ContinueWhenAll(new Task[] { pending.Task, Task.CompletedTask }, all => Console.WriteLine("ContinueWhenAll ran after the last task"), Sync);
        Console.WriteLine("ContinueWhenAll before the last task: " + waiting.Status);
        pending.SetResult(1);
        Console.WriteLine("then: " + waiting.Status);

        CancellationTokenSource canceled = new CancellationTokenSource();
        canceled.Cancel();
        Show("All with a canceled token", f.ContinueWhenAll(tasks, all => { }, canceled.Token));
        Show("Any with a canceled token", f.ContinueWhenAny(one, t => { }, canceled.Token));
        Show("All with a canceled token, LazyCancellation", f.ContinueWhenAll(tasks, all => { }, canceled.Token, TaskContinuationOptions.LazyCancellation, s));

        Action[] failures =
        {
            () => f.ContinueWhenAll(null, all => { }),
            () => f.ContinueWhenAll(new Task[0], all => { }),
            () => f.ContinueWhenAll(new Task[] { null }, all => { }),
            () => f.ContinueWhenAll(tasks, (Action<Task[]>)null),
            () => f.ContinueWhenAll(tasks, all => { }, TaskContinuationOptions.OnlyOnRanToCompletion),
            () => f.ContinueWhenAll(tasks, all => { }, none, Sync, null),
            () => f.ContinueWhenAny(null, t => { }),
            () => f.ContinueWhenAny(new Task[0], t => { }),
            () => f.ContinueWhenAny(new Task[] { Task.CompletedTask, null }, t => { }),
            () => f.ContinueWhenAny(tasks, (Action<Task>)null),
            () => f.ContinueWhenAny(tasks, t => { }, TaskContinuationOptions.NotOnCanceled),
            () => g.ContinueWhenAny(new Task<int>[0], t => "x"),
        };
        foreach (Action failure in failures)
        {
            try
            {
                failure();
                Console.WriteLine("accepted");
            }
            catch (ArgumentException exception)
            {
                Console.WriteLine(exception.GetType().Name + " " + exception.ParamName + ": " + exception.Message);
            }
        }
    }

    static void Main()
    {
        Constructors();
        StartNew();
        FromAsync();
        Continuations();
    }
}

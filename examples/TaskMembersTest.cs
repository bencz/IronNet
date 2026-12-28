using System;
using System.Collections.Generic;
using System.Threading;
using System.Threading.Tasks;

// Task members beyond running a delegate: Id and CurrentId, CreationOptions, AsyncState, the IAsyncResult view,
// Dispose, which tasks Start and RunSynchronously refuse, the constructors' validation, WaitAll and WaitAny, the
// outcome of WhenAll, WhenAny, Unwrap and Run over tasks, and TaskCompletionSource's messages.
class TaskMembersTest
{
    static void Print(string name, Exception exception)
    {
        string param = exception is ArgumentException argument ? " [" + argument.ParamName + "]" : "";
        Console.WriteLine(name + ": " + exception.GetType().Name + ": " + exception.Message + param);
    }

    static void Try(string name, Action action)
    {
        try
        {
            action();
            Console.WriteLine(name + ": no exception");
        }
        catch (Exception exception)
        {
            Print(name, exception);
        }
    }

    static void Identity()
    {
        Console.WriteLine("-- identity and options");
        Task a = new Task(() => { });
        Task b = new Task(() => { });
        Console.WriteLine("ids positive, distinct and stable: " + (a.Id > 0 && b.Id > 0 && a.Id != b.Id && a.Id == a.Id));
        Console.WriteLine("CompletedTask: " + Task.CompletedTask.Status + ", same instance " + (Task.CompletedTask == Task.CompletedTask) + ", options " + Task.CompletedTask.CreationOptions);
        Task<int> inside = Task.Run(() => Task.CurrentId.Value);
        Console.WriteLine("CurrentId inside Task.Run is its Id: " + (inside.Result == inside.Id));
        Console.WriteLine("Task.Run options: " + inside.CreationOptions);
        Console.WriteLine("options kept: " + new Task(() => { }, TaskCreationOptions.LongRunning | TaskCreationOptions.PreferFairness).CreationOptions);
        Console.WriteLine("AsyncState: " + new Task(o => { }, "state").AsyncState + ", " + (new Task(() => { }).AsyncState == null));
        Console.WriteLine("TaskCompletionSource state: " + new TaskCompletionSource<int>("tcs").Task.AsyncState + ", options " + new TaskCompletionSource<int>(TaskCreationOptions.RunContinuationsAsynchronously).Task.CreationOptions);
        Console.WriteLine("WhenAll hides its state: " + (Task.WhenAll(Task.Delay(1), Task.Delay(1)).AsyncState == null));
        Console.WriteLine("FromResult status: " + Task.FromResult(3).Status + ", Delay(0) is CompletedTask: " + (Task.Delay(0) == Task.CompletedTask));
        Console.WriteLine("FromResult(true) cached: " + (Task.FromResult(true) == Task.FromResult(true)) + ", FromResult(5) cached: " + (Task.FromResult(5) == Task.FromResult(5)) +
                          ", FromResult(50) new: " + (Task.FromResult(50) != Task.FromResult(50)));
        Console.WriteLine("FromResult<string>(null) cached: " + (Task.FromResult<string>(null) == Task.FromResult<string>(null)));
    }

    static void AsyncResult()
    {
        Console.WriteLine("-- IAsyncResult and Dispose");
        ManualResetEvent gate = new ManualResetEvent(false);
        Task task = Task.Run(() => gate.WaitOne());
        IAsyncResult result = task;
        Console.WriteLine("CompletedSynchronously: " + result.CompletedSynchronously + ", AsyncState null: " + (result.AsyncState == null));
        WaitHandle handle = result.AsyncWaitHandle;
        Console.WriteLine("handle before completion: " + handle.WaitOne(0));
        gate.Set();
        Console.WriteLine("handle completes: " + handle.WaitOne(5000) + ", IsCompleted " + result.IsCompleted);
        Console.WriteLine("same handle: " + (handle == result.AsyncWaitHandle));
        Console.WriteLine("handle of a completed task: " + ((IAsyncResult)Task.FromResult(1)).AsyncWaitHandle.WaitOne(0));
        task.Dispose();
        Try("AsyncWaitHandle after Dispose", () => { WaitHandle unused = result.AsyncWaitHandle; });
        Console.WriteLine("Status after Dispose: " + task.Status);
        Task.CompletedTask.Dispose();
        Console.WriteLine("CompletedTask after Dispose: " + ((IAsyncResult)Task.CompletedTask).AsyncWaitHandle.WaitOne(0));
        Try("Dispose of a pending task", () => new TaskCompletionSource<int>().Task.Dispose());
        Try("Dispose of a created task", () => new Task(() => { }).Dispose());
    }

    static void StartRules()
    {
        Console.WriteLine("-- Start and RunSynchronously");
        Task<int> promise = new TaskCompletionSource<int>().Task;
        Try("Start a promise", () => promise.Start());
        Try("RunSynchronously a promise", () => promise.RunSynchronously());
        Task continuation = new TaskCompletionSource<int>().Task.ContinueWith(t => { });
        Try("Start a continuation", () => continuation.Start());
        Try("RunSynchronously a continuation", () => continuation.RunSynchronously());
        Try("Start a completed task", () => Task.CompletedTask.Start());
        Try("RunSynchronously a completed task", () => Task.CompletedTask.RunSynchronously());
        Task started = new Task(() => { });
        started.Start();
        started.Wait();
        Try("RunSynchronously a started task", () => started.RunSynchronously());
        Task run = new Task(() => { });
        run.RunSynchronously();
        Try("Start after RunSynchronously", () => run.Start());

        Task<string> throwing = new Task<string>(() => throw new FormatException("bad"));
        throwing.RunSynchronously();
        Console.WriteLine("RunSynchronously of a throwing task: " + throwing.Status + " " + throwing.Exception.InnerException.Message);

        Try("Task(null Action)", () => new Task((Action)null));
        Try("Task(null Action<object>)", () => new Task((Action<object>)null, null));
        Try("Task<int>(null Func)", () => new Task<int>((Func<int>)null));
        Try("Task<int>(null Func<object>)", () => new Task<int>((Func<object, int>)null, null));
        Try("Task(bad options)", () => new Task(() => { }, (TaskCreationOptions)0x80));
        Try("TaskCompletionSource(bad options)", () => new TaskCompletionSource<int>(TaskCreationOptions.LongRunning));
        Try("TaskCompletionSource(DenyChildAttach)", () => new TaskCompletionSource<int>(TaskCreationOptions.DenyChildAttach));
    }

    static void Waits()
    {
        Console.WriteLine("-- WaitAll and WaitAny");
        Task ok = Task.CompletedTask;
        Task faulted1 = Task.FromException(new InvalidOperationException("first"));
        Task faulted2 = Task.FromException(new FormatException("second"));
        Task canceled = Task.FromCanceled(new CancellationToken(true));
        try
        {
            Task.WaitAll(ok, faulted2, canceled, faulted1);
        }
        catch (AggregateException exception)
        {
            List<string> names = new List<string>();
            foreach (Exception inner in exception.InnerExceptions)
            {
                names.Add(inner.GetType().Name);
            }
            Console.WriteLine("WaitAll exceptions in task order: " + string.Join(", ", names));
        }
        try
        {
            Task.WaitAll(ok, canceled);
        }
        catch (AggregateException exception)
        {
            Console.WriteLine("WaitAll with a canceled task: " + exception.InnerExceptions.Count + " " + exception.InnerException.GetType().Name);
        }
        CancellationTokenSource cts = new CancellationTokenSource();
        cts.Cancel();
        Try("WaitAll with a canceled token", () => Task.WaitAll(new[] { ok }, cts.Token));
        Console.WriteLine("WaitAll timeout: " + Task.WaitAll(new[] { new TaskCompletionSource<int>().Task }, 10));
        Console.WriteLine("WaitAll empty: " + Task.WaitAll(new Task[0], 0));
        Try("WaitAll null element", () => Task.WaitAll(ok, null));
        Try("WaitAll null", () => Task.WaitAll((Task[])null));
        Try("WaitAll bad timeout", () => Task.WaitAll(new[] { ok }, -2));
        Try("WaitAll bad TimeSpan", () => Task.WaitAll(new[] { ok }, TimeSpan.FromMilliseconds(-2)));

        Task pending = new TaskCompletionSource<int>().Task;
        Console.WriteLine("WaitAny first completed index: " + Task.WaitAny(pending, faulted1, ok));
        Console.WriteLine("WaitAny timeout: " + Task.WaitAny(new[] { pending }, 10));
        Console.WriteLine("WaitAny empty: " + Task.WaitAny(new Task[0], 0));
        Console.WriteLine("WaitAny later: " + Task.WaitAny(pending, Task.Delay(20)));
        Try("WaitAny null element", () => Task.WaitAny(ok, null));
        Try("WaitAny null", () => Task.WaitAny((Task[])null));
        Try("WaitAny canceled token", () => Task.WaitAny(new[] { pending }, cts.Token));
        Try("WaitAny bad TimeSpan", () => Task.WaitAny(new[] { ok }, TimeSpan.FromMilliseconds(-2)));
        Try("Wait bad timeout", () => ok.Wait(-2));
        Try("Wait of a faulted task", () => faulted1.Wait());
        Try("Wait of a canceled task", () => canceled.Wait());
        Try("Wait with a canceled token", () => pending.Wait(cts.Token));
        Console.WriteLine("Wait with a canceled token on a completed task: " + ok.Wait(0, cts.Token));
    }

    static void Combinators()
    {
        Console.WriteLine("-- WhenAll, WhenAny, Unwrap and Run");
        TaskCompletionSource<int> first = new TaskCompletionSource<int>();
        TaskCompletionSource<int> second = new TaskCompletionSource<int>();
        Task all = Task.WhenAll(first.Task, second.Task);
        second.SetException(new FormatException("second"));
        first.SetException(new InvalidOperationException("first"));
        Console.WriteLine("WhenAll exceptions in completion order: " + all.Exception.InnerExceptions[0].Message + ", " + all.Exception.InnerExceptions[1].Message);
        TaskCompletionSource<int> third = new TaskCompletionSource<int>();
        TaskCompletionSource<int> fourth = new TaskCompletionSource<int>();
        Task<int[]> allResults = Task.WhenAll(third.Task, fourth.Task);
        fourth.SetException(new FormatException("fourth"));
        third.SetException(new InvalidOperationException("third"));
        Console.WriteLine("WhenAll<int> exceptions in task order: " + allResults.Exception.InnerExceptions[0].Message + ", " + allResults.Exception.InnerExceptions[1].Message);
        Task single = Task.Delay(1);
        Console.WriteLine("WhenAll of one task returns it: " + (Task.WhenAll(single) == single) + ", of a List: " + (Task.WhenAll(new List<Task> { single }) == single));
        Console.WriteLine("WhenAll of none: " + (Task.WhenAll() == Task.CompletedTask) + ", WhenAll<int> of none: " + Task.WhenAll(new Task<int>[0]).Result.Length);
        Task canceledAll = Task.WhenAll(Task.FromCanceled(new CancellationToken(true)), Task.CompletedTask);
        Console.WriteLine("WhenAll with a canceled task: " + canceledAll.Status);
        Try("WhenAll null element", () => Task.WhenAll(Task.CompletedTask, null));
        Try("WhenAll<int> null element", () => Task.WhenAll(Task.FromResult(1), null));
        Try("WhenAll null", () => Task.WhenAll((Task[])null));
        Try("WhenAll IEnumerable null", () => Task.WhenAll((IEnumerable<Task>)null));

        Task<Task> any = Task.WhenAny(new TaskCompletionSource<int>().Task, Task.CompletedTask);
        Console.WriteLine("WhenAny of a completed task: " + any.Status + " " + (any.Result == Task.CompletedTask));
        TaskCompletionSource<int> a = new TaskCompletionSource<int>();
        TaskCompletionSource<int> b = new TaskCompletionSource<int>();
        Task<Task<int>> anyResult = Task.WhenAny(a.Task, b.Task);
        Console.WriteLine("WhenAny pending: " + anyResult.Status);
        b.SetException(new FormatException());
        Console.WriteLine("WhenAny completes with the faulted task: " + anyResult.Status + " " + (anyResult.Result == b.Task));
        Task<Task> anyList = Task.WhenAny(new List<Task> { new TaskCompletionSource<int>().Task, Task.Delay(5), new TaskCompletionSource<int>().Task });
        Console.WriteLine("WhenAny of three: " + anyList.Result.Status);
        Try("WhenAny empty", () => Task.WhenAny(new Task[0]));
        Try("WhenAny null element", () => Task.WhenAny(Task.CompletedTask, null));
        Try("WhenAny null", () => Task.WhenAny((Task[])null));
        Try("WhenAny empty list", () => Task.WhenAny(new List<Task>()));

        Task<Task<int>> outer = Task.FromResult(Task.FromResult(4));
        Console.WriteLine("Unwrap of a completed outer task returns the inner one: " + (outer.Unwrap() == outer.Result));
        Console.WriteLine("Unwrap of a null inner task: " + Task.FromResult<Task>(null).Unwrap().Status);
        TaskCompletionSource<Task<int>> outerSource = new TaskCompletionSource<Task<int>>();
        Task<int> unwrapped = outerSource.Task.Unwrap();
        TaskCompletionSource<int> innerSource = new TaskCompletionSource<int>();
        outerSource.SetResult(innerSource.Task);
        Console.WriteLine("Unwrap waits for the inner task: " + unwrapped.Status);
        innerSource.SetResult(12);
        Console.WriteLine("then: " + unwrapped.Result);
        Task<Task> faultedOuter = Task.FromException<Task>(new FormatException("outer"));
        Console.WriteLine("Unwrap of a faulted outer task: " + faultedOuter.Unwrap().Status);
        Try("Unwrap(null)", () => TaskExtensions.Unwrap((Task<Task>)null));

        CancellationTokenSource cts = new CancellationTokenSource();
        Task ran = Task.Run(() =>
        {
            cts.Cancel();
            cts.Token.ThrowIfCancellationRequested();
            return Task.CompletedTask;
        }, cts.Token);
        try
        {
            ran.Wait();
        }
        catch (AggregateException)
        {
        }
        Console.WriteLine("Run(Func<Task>) whose function throws OperationCanceledException: " + ran.Status);
        Task<int> runOther = Task.Run(() => (Task<int>)Task.FromException<int>(new OperationCanceledException()));
        try
        {
            runOther.Wait();
        }
        catch (AggregateException)
        {
        }
        Console.WriteLine("Run(Func<Task<int>>) whose inner task faults with OperationCanceledException: " + runOther.Status);
        Console.WriteLine("Run(Func<Task<int>>): " + Task.Run(() => Task.FromResult(21)).Result);
        Console.WriteLine("Run(Func<Task>) of a null task: " + RunStatus(() => Task.Run(() => (Task)null)));
        CancellationTokenSource early = new CancellationTokenSource();
        early.Cancel();
        Console.WriteLine("Run with a canceled token: " + Task.Run(() => Task.CompletedTask, early.Token).Status);
    }

    static TaskStatus RunStatus(Func<Task> start)
    {
        Task task = start();
        try
        {
            task.Wait();
        }
        catch (AggregateException)
        {
        }

        return task.Status;
    }

    static void CompletionSource()
    {
        Console.WriteLine("-- TaskCompletionSource");
        TaskCompletionSource<int> source = new TaskCompletionSource<int>();
        source.SetResult(1);
        Try("SetResult twice", () => source.SetResult(2));
        Try("SetException after completion", () => source.SetException(new Exception()));
        Try("SetCanceled after completion", () => source.SetCanceled());
        Console.WriteLine("TrySetResult after completion: " + source.TrySetResult(3));
        Try("TrySetException(null)", () => new TaskCompletionSource<int>().TrySetException((Exception)null));
        Try("TrySetException(null list)", () => new TaskCompletionSource<int>().TrySetException((IEnumerable<Exception>)null));
        Try("TrySetException(empty)", () => new TaskCompletionSource<int>().TrySetException(new Exception[0]));
        Try("TrySetException(null element)", () => new TaskCompletionSource<int>().TrySetException(new Exception[] { null }));
        TaskCompletionSource<int> many = new TaskCompletionSource<int>();
        many.SetException(new Exception[] { new FormatException("a"), new InvalidOperationException("b") });
        Console.WriteLine("SetException(list): " + many.Task.Exception.InnerExceptions.Count);
        TaskCompletionSource<int> canceled = new TaskCompletionSource<int>();
        CancellationTokenSource cts = new CancellationTokenSource();
        cts.Cancel();
        canceled.SetCanceled(cts.Token);
        try
        {
            canceled.Task.Wait();
        }
        catch (AggregateException exception)
        {
            TaskCanceledException tce = (TaskCanceledException)exception.InnerException;
            Console.WriteLine("SetCanceled(token): token kept " + (tce.CancellationToken == cts.Token) + ", task " + (tce.Task == canceled.Task));
        }
    }

    static void Main()
    {
        Identity();
        AsyncResult();
        StartRules();
        Waits();
        Combinators();
        CompletionSource();
    }
}

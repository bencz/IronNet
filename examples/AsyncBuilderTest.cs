using System;
using System.Collections.Generic;
using System.Runtime.CompilerServices;
using System.Threading;
using System.Threading.Tasks;

// The async method builders: tasks of methods that complete synchronously (cached ones included), status and
// exceptions of faulted and canceled methods, locals kept across many real suspensions, the order of continuations
// posted to a SynchronizationContext, several awaits of one task, the first await continuation run inline by the
// completing thread (not with RunContinuationsAsynchronously), a hand-written struct state machine (C# emits struct
// state machines in optimized builds) and the ValueTask builders.
class AsyncBuilderTest
{
    static async Task Empty()
    {
    }

    static async Task<int> Value(int value)
    {
        return value;
    }

    static async Task<bool> Flag(bool value)
    {
        return value;
    }

    static async Task<string> Text(string value)
    {
        return value;
    }

    static async Task<int> AwaitCompleted(int value)
    {
        return await Task.FromResult(value) + await Value(1);
    }

    static async Task ThrowSynchronously()
    {
        throw new InvalidOperationException("sync failure");
    }

    static async Task<int> ThrowAfterYield()
    {
        await Task.Yield();
        throw new ArgumentException("async failure");
    }

    static async Task CancelSynchronously(CancellationToken token)
    {
        throw new OperationCanceledException("sync cancel", token);
    }

    static async Task<int> CancelAfterYield()
    {
        await Task.Yield();
        throw new OperationCanceledException("async cancel");
    }

    static async Task<long> SumWithYields(int count)
    {
        long sum = 0;
        string marker = "m";
        for (int i = 1; i <= count; i++)
        {
            await Task.Yield();
            sum += i;
            if (i % 50 == 0)
            {
                marker += i;
            }
        }
        return sum * 1000 + marker.Length;
    }

    static async Task<int> Chain(int depth)
    {
        if (depth == 0)
        {
            await Task.Delay(1);
            return 0;
        }
        return await Chain(depth - 1) + 1;
    }

    static async Task<int> ChainFailure(int depth)
    {
        if (depth == 0)
        {
            await Task.Yield();
            throw new FormatException("deep failure");
        }
        return await ChainFailure(depth - 1) + 1;
    }

    static async ValueTask<int> ValueTaskSync(int value)
    {
        return value * 2;
    }

    static async ValueTask<int> ValueTaskAsync(int value)
    {
        await Task.Yield();
        return value * 3;
    }

    static async ValueTask ValueTaskEmpty()
    {
    }

    static void Report(string name, Task task)
    {
        string text = name + ": " + task.Status + " completed=" + task.IsCompleted + " faulted=" + task.IsFaulted + " canceled=" + task.IsCanceled;
        text += " exception=" + (task.Exception == null ? "null" : task.Exception.InnerExceptions.Count + " " + task.Exception.InnerException.GetType().Name + " " + task.Exception.InnerException.Message);
        Console.WriteLine(text);
    }

    static string Describe(Exception exception)
    {
        if (exception is AggregateException aggregate)
        {
            return "AggregateException(" + aggregate.InnerExceptions.Count + ": " + Describe(aggregate.InnerException) + ")";
        }
        return exception.GetType().Name + " '" + exception.Message + "'";
    }

    static void Synchronous()
    {
        Console.WriteLine("-- synchronous completion");
        Task empty = Empty();
        Report("Empty", empty);
        Console.WriteLine("Empty is CompletedTask: " + ReferenceEquals(empty, Task.CompletedTask));
        Console.WriteLine("Empty twice same: " + ReferenceEquals(Empty(), Empty()));
        Console.WriteLine("Empty is Task<object>: " + (empty is Task<object>));
        Console.WriteLine("Value(5).Result: " + Value(5).Result);
        Console.WriteLine("Value(-1) cached: " + ReferenceEquals(Value(-1), Value(-1)));
        Console.WriteLine("Value(0) cached: " + ReferenceEquals(Value(0), Value(0)));
        Console.WriteLine("Value(8) cached: " + ReferenceEquals(Value(8), Value(8)));
        Console.WriteLine("Value(9) cached: " + ReferenceEquals(Value(9), Value(9)));
        Console.WriteLine("Value(-2) cached: " + ReferenceEquals(Value(-2), Value(-2)));
        Console.WriteLine("Value(3) is FromResult(3): " + ReferenceEquals(Value(3), Task.FromResult(3)));
        Console.WriteLine("Flag(true) cached: " + ReferenceEquals(Flag(true), Flag(true)) + " " + Flag(true).Result);
        Console.WriteLine("Flag(false) cached: " + ReferenceEquals(Flag(false), Flag(false)) + " " + Flag(false).Result);
        Console.WriteLine("true vs false: " + ReferenceEquals((Task)Flag(true), (Task)Flag(false)));
        Console.WriteLine("Text(null) cached: " + ReferenceEquals(Text(null), Text(null)) + " " + (Text(null).Result == null));
        Console.WriteLine("Text(\"a\") cached: " + ReferenceEquals(Text("a"), Text("a")) + " " + Text("a").Result);
        Console.WriteLine("FromResult<string>(null) cached: " + ReferenceEquals(Task.FromResult<string>(null), Task.FromResult<string>(null)));
        Console.WriteLine("FromResult<object>(null) cached: " + ReferenceEquals(Task.FromResult<object>(null), Task.FromResult<object>(null)));
        Task<int> awaited = AwaitCompleted(41);
        Report("AwaitCompleted", awaited);
        Console.WriteLine("AwaitCompleted result: " + awaited.Result);
        Console.WriteLine("GetAwaiter().GetResult(): " + Value(7).GetAwaiter().GetResult());
        Console.WriteLine("Wait(0) on completed: " + Value(7).Wait(0));
        Task<int> source = new TaskCompletionSource<int>().Task;
        Console.WriteLine("incomplete Wait(0): " + source.Wait(0) + " " + source.Status);
    }

    static void Failures()
    {
        Console.WriteLine("-- failures");
        Task sync = ThrowSynchronously();
        Report("ThrowSynchronously", sync);
        Exception first = null;
        try
        {
            sync.GetAwaiter().GetResult();
        }
        catch (Exception exception)
        {
            first = exception;
            Console.WriteLine("GetResult: " + Describe(exception));
        }
        try
        {
            sync.GetAwaiter().GetResult();
        }
        catch (Exception exception)
        {
            Console.WriteLine("GetResult again same: " + ReferenceEquals(first, exception));
            Console.WriteLine("same as Exception.InnerException: " + ReferenceEquals(exception, sync.Exception.InnerException));
        }
        try
        {
            sync.Wait();
        }
        catch (Exception exception)
        {
            Console.WriteLine("Wait: " + Describe(exception));
        }

        Task<int> later = ThrowAfterYield();
        try
        {
            Console.WriteLine(later.Result);
        }
        catch (Exception exception)
        {
            Console.WriteLine("Result: " + Describe(exception));
        }
        Report("ThrowAfterYield", later);

        Task<int> chain = ChainFailure(5);
        try
        {
            chain.GetAwaiter().GetResult();
        }
        catch (Exception exception)
        {
            Console.WriteLine("ChainFailure: " + Describe(exception));
        }
        Report("ChainFailure", chain);
    }

    static void Cancellation()
    {
        Console.WriteLine("-- cancellation");
        CancellationTokenSource cts = new CancellationTokenSource();
        cts.Cancel();
        Task sync = CancelSynchronously(cts.Token);
        Report("CancelSynchronously", sync);
        Exception first = null;
        try
        {
            sync.GetAwaiter().GetResult();
        }
        catch (Exception exception)
        {
            first = exception;
            Console.WriteLine("GetResult: " + Describe(exception));
            Console.WriteLine("token kept: " + (((OperationCanceledException)exception).CancellationToken == cts.Token));
        }
        try
        {
            sync.GetAwaiter().GetResult();
        }
        catch (Exception exception)
        {
            Console.WriteLine("GetResult again same: " + ReferenceEquals(first, exception));
        }
        try
        {
            sync.Wait();
        }
        catch (Exception exception)
        {
            Console.WriteLine("Wait: " + Describe(exception));
        }

        Task<int> later = CancelAfterYield();
        try
        {
            Console.WriteLine(later.GetAwaiter().GetResult());
        }
        catch (Exception exception)
        {
            Console.WriteLine("CancelAfterYield: " + Describe(exception));
        }
        try
        {
            Console.WriteLine(later.Result);
        }
        catch (Exception exception)
        {
            Console.WriteLine("Result: " + Describe(exception));
        }
        Report("CancelAfterYield", later);

        TaskCompletionSource<int> source = new TaskCompletionSource<int>();
        source.SetCanceled();
        try
        {
            source.Task.GetAwaiter().GetResult();
        }
        catch (Exception exception)
        {
            Console.WriteLine("TCS canceled: " + Describe(exception));
        }
    }

    static void Suspensions()
    {
        Console.WriteLine("-- suspensions");
        Task<long> sum = SumWithYields(200);
        Console.WriteLine("SumWithYields: " + sum.Result);
        Report("SumWithYields", sum);
        Console.WriteLine("Chain(20): " + Chain(20).Result);
        Task<int>[] tasks = new Task<int>[8];
        for (int i = 0; i < tasks.Length; i++)
        {
            tasks[i] = Chain(i);
        }
        Task.WaitAll(tasks);
        string results = "";
        for (int i = 0; i < tasks.Length; i++)
        {
            results += tasks[i].Result + " ";
        }
        Console.WriteLine("parallel chains: " + results);
    }

    sealed class QueueContext : SynchronizationContext
    {
        private readonly Queue<KeyValuePair<SendOrPostCallback, object>> _queue = new Queue<KeyValuePair<SendOrPostCallback, object>>();

        public override void Post(SendOrPostCallback d, object state)
        {
            lock (_queue)
            {
                _queue.Enqueue(new KeyValuePair<SendOrPostCallback, object>(d, state));
                Monitor.PulseAll(_queue);
            }
        }

        public void RunUntil(Task task)
        {
            while (true)
            {
                KeyValuePair<SendOrPostCallback, object> item;
                lock (_queue)
                {
                    while (_queue.Count == 0)
                    {
                        if (task.IsCompleted)
                        {
                            return;
                        }
                        Monitor.Wait(_queue, 10);
                    }
                    item = _queue.Dequeue();
                }
                SynchronizationContext previous = Current;
                SetSynchronizationContext(this);
                try
                {
                    item.Key(item.Value);
                }
                finally
                {
                    SetSynchronizationContext(previous);
                }
            }
        }
    }

    static List<string> s_log = new List<string>();

    static async Task Waiter(string name, Task gate)
    {
        s_log.Add(name + " before");
        await gate;
        s_log.Add(name + " after on context " + (SynchronizationContext.Current is QueueContext));
    }

    static async Task Steps()
    {
        for (int i = 0; i < 3; i++)
        {
            await Task.Yield();
            s_log.Add("step " + i + " on context " + (SynchronizationContext.Current is QueueContext));
        }
    }

    static void ContinuationOrder()
    {
        Console.WriteLine("-- continuation order");
        QueueContext context = new QueueContext();
        SynchronizationContext previous = SynchronizationContext.Current;
        SynchronizationContext.SetSynchronizationContext(context);
        TaskCompletionSource<bool> gateA = new TaskCompletionSource<bool>();
        TaskCompletionSource<bool> gateB = new TaskCompletionSource<bool>();
        TaskCompletionSource<bool> gateC = new TaskCompletionSource<bool>();
        Task a = Waiter("a", gateA.Task);
        Task b = Waiter("b", gateB.Task);
        Task c = Waiter("c", gateC.Task);
        Task steps = Steps();
        SynchronizationContext.SetSynchronizationContext(previous);
        s_log.Add("set results b a c");
        gateB.SetResult(true);
        gateA.SetResult(true);
        gateC.SetResult(true);
        Task all = Task.WhenAll(a, b, c, steps);
        context.RunUntil(all);
        all.Wait();
        foreach (string line in s_log)
        {
            Console.WriteLine(line);
        }

        TaskCompletionSource<int> shared = new TaskCompletionSource<int>();
        Task<int>[] awaiting = new Task<int>[5];
        for (int i = 0; i < awaiting.Length; i++)
        {
            awaiting[i] = AddAfter(shared.Task, i * 100);
        }
        shared.SetResult(7);
        Task.WaitAll(awaiting);
        string results = "";
        for (int i = 0; i < awaiting.Length; i++)
        {
            results += awaiting[i].Result + " ";
        }
        Console.WriteLine("awaits of one task: " + results);

        s_log.Clear();
        SynchronizationContext.SetSynchronizationContext(context);
        TaskCompletionSource<bool> gate = new TaskCompletionSource<bool>();
        Task first = Waiter("first", gate.Task);
        Task second = Waiter("second", gate.Task);
        Task third = Waiter("third", gate.Task);
        SynchronizationContext.SetSynchronizationContext(previous);
        gate.SetResult(true);
        Task three = Task.WhenAll(first, second, third);
        context.RunUntil(three);
        three.Wait();
        foreach (string line in s_log)
        {
            Console.WriteLine(line);
        }
    }

    static async Task<int> RecordThread(Task<int> gate, int[] thread)
    {
        int value = await gate;
        thread[0] = Thread.CurrentThread.ManagedThreadId;
        return value + 1;
    }

    static async Task<int> AwaitChain(Task<int> gate, int depth)
    {
        if (depth == 0)
        {
            return await gate;
        }
        return await AwaitChain(gate, depth - 1) + 1;
    }

    static void Inline()
    {
        Console.WriteLine("-- inline continuations");
        int[] thread = new int[1];
        TaskCompletionSource<int> source = new TaskCompletionSource<int>();
        Task<int> waiter = RecordThread(source.Task, thread);
        source.SetResult(41);
        Console.WriteLine("completed by SetResult: " + waiter.IsCompleted + " " + waiter.Result + " same thread: " + (thread[0] == Thread.CurrentThread.ManagedThreadId));

        TaskCompletionSource<int> asynchronous = new TaskCompletionSource<int>(TaskCreationOptions.RunContinuationsAsynchronously);
        Task<int> later = RecordThread(asynchronous.Task, thread);
        asynchronous.SetResult(1);
        Console.WriteLine("asynchronous result: " + later.Result + " same thread: " + (thread[0] == Thread.CurrentThread.ManagedThreadId));

        // How deep a chain resumes inline depends on the native stack each level takes, so only a short chain is
        // required to complete inside SetResult; a longer one only has to complete.
        TaskCompletionSource<int> chained = new TaskCompletionSource<int>();
        Task<int> chain = AwaitChain(chained.Task, 5);
        chained.SetResult(0);
        Console.WriteLine("chain of 5 completed by SetResult: " + chain.IsCompleted + " " + chain.Result);
        TaskCompletionSource<int> longChained = new TaskCompletionSource<int>();
        Task<int> longChain = AwaitChain(longChained.Task, 20);
        longChained.SetResult(0);
        Console.WriteLine("chain of 20: " + longChain.Result);

        new TaskCompletionSource<int>(TaskCreationOptions.AttachedToParent | TaskCreationOptions.RunContinuationsAsynchronously);
        try
        {
            new TaskCompletionSource<int>(TaskCreationOptions.LongRunning);
        }
        catch (ArgumentOutOfRangeException exception)
        {
            Console.WriteLine("LongRunning: " + exception.ParamName);
        }
    }

    static async Task<int> AddAfter(Task<int> task, int value)
    {
        return await task + value;
    }

    struct ManualStateMachine : IAsyncStateMachine
    {
        public int State;
        public AsyncTaskMethodBuilder<int> Builder;
        public int Counter;
        public int Limit;
        private YieldAwaitable.YieldAwaiter _awaiter;

        public void MoveNext()
        {
            try
            {
                if (State == 1)
                {
                    _awaiter.GetResult();
                    Counter++;
                }
                while (Counter < Limit)
                {
                    _awaiter = Task.Yield().GetAwaiter();
                    if (!_awaiter.IsCompleted)
                    {
                        State = 1;
                        Builder.AwaitUnsafeOnCompleted(ref _awaiter, ref this);
                        return;
                    }
                    Counter++;
                }
            }
            catch (Exception exception)
            {
                State = -2;
                Builder.SetException(exception);
                return;
            }
            State = -2;
            Builder.SetResult(Counter * 10);
        }

        public void SetStateMachine(IAsyncStateMachine stateMachine)
        {
            Builder.SetStateMachine(stateMachine);
        }
    }

    static Task<int> RunManual(int limit)
    {
        ManualStateMachine machine = new ManualStateMachine();
        machine.Builder = AsyncTaskMethodBuilder<int>.Create();
        machine.State = -1;
        machine.Limit = limit;
        machine.Builder.Start(ref machine);
        return machine.Builder.Task;
    }

    static void StructStateMachine()
    {
        Console.WriteLine("-- struct state machine");
        Task<int> none = RunManual(0);
        Console.WriteLine("limit 0: " + none.Status + " " + none.Result + " cached " + ReferenceEquals(none, Task.FromResult(0)));
        Task<int> many = RunManual(25);
        Console.WriteLine("limit 25: " + many.Result + " " + many.Status);
    }

    static void ValueTasks()
    {
        Console.WriteLine("-- value tasks");
        ValueTask<int> sync = ValueTaskSync(21);
        Console.WriteLine("sync: " + sync.IsCompleted + " " + sync.IsCompletedSuccessfully + " " + sync.Result);
        ValueTask<int> later = ValueTaskAsync(5);
        Console.WriteLine("async: " + later.AsTask().Result);
        ValueTask empty = ValueTaskEmpty();
        Console.WriteLine("empty: " + empty.IsCompleted + " " + empty.IsCompletedSuccessfully);
        empty.GetAwaiter().GetResult();
    }

    static void Main()
    {
        Synchronous();
        Failures();
        Cancellation();
        Suspensions();
        ContinuationOrder();
        Inline();
        StructStateMachine();
        ValueTasks();
    }
}

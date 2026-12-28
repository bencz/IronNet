using System;
using System.Threading;
using System.Threading.Tasks;

// Task.ContinueWith and Task<TResult>.ContinueWith: every overload of the four families of each, the NotOn and OnlyOn
// options, ExecuteSynchronously, LazyCancellation, a token that cancels a pending continuation, invalid options, the
// creation options a continuation inherits, attached children, and the order of synchronous continuations.
class TaskContinueWithTest
{
    static readonly TaskScheduler Scheduler = TaskScheduler.Default;
    static readonly CancellationToken None = CancellationToken.None;
    const TaskContinuationOptions Sync = TaskContinuationOptions.ExecuteSynchronously;

    static void Show(string name, Task task)
    {
        try
        {
            task.Wait();
        }
        catch (AggregateException)
        {
        }

        string result = task is Task<string> withResult && task.Status == TaskStatus.RanToCompletion ? " = " + withResult.Result : "";
        Console.WriteLine(name + ": " + task.Status + result + (task.AsyncState != null ? " state " + task.AsyncState : ""));
    }

    static void TaskFamilies()
    {
        Console.WriteLine("-- Task.ContinueWith overloads");
        Task done = Task.CompletedTask;
        Show("Action", done.ContinueWith(t => { }));
        Show("Action, token", done.ContinueWith(t => { }, None));
        Show("Action, scheduler", done.ContinueWith(t => { }, Scheduler));
        Show("Action, options", done.ContinueWith(t => { }, Sync));
        Show("Action, all", done.ContinueWith(t => { }, None, Sync, Scheduler));
        Show("Action state", done.ContinueWith((t, s) => { }, "s1"));
        Show("Action state, token", done.ContinueWith((t, s) => { }, "s2", None));
        Show("Action state, scheduler", done.ContinueWith((t, s) => { }, "s3", Scheduler));
        Show("Action state, options", done.ContinueWith((t, s) => { }, "s4", Sync));
        Show("Action state, all", done.ContinueWith((t, s) => { }, "s5", None, Sync, Scheduler));
        Show("Func", done.ContinueWith(t => "f1"));
        Show("Func, token", done.ContinueWith(t => "f2", None));
        Show("Func, scheduler", done.ContinueWith(t => "f3", Scheduler));
        Show("Func, options", done.ContinueWith(t => "f4", Sync));
        Show("Func, all", done.ContinueWith(t => "f5", None, Sync, Scheduler));
        Show("Func state", done.ContinueWith((t, s) => "g" + s, "1"));
        Show("Func state, token", done.ContinueWith((t, s) => "g" + s, "2", None));
        Show("Func state, scheduler", done.ContinueWith((t, s) => "g" + s, "3", Scheduler));
        Show("Func state, options", done.ContinueWith((t, s) => "g" + s, "4", Sync));
        Show("Func state, all", done.ContinueWith((t, s) => "g" + s, "5", None, Sync, Scheduler));
    }

    static void ResultFamilies()
    {
        Console.WriteLine("-- Task<TResult>.ContinueWith overloads");
        Task<int> done = Task.FromResult(7);
        Show("Action", done.ContinueWith(t => { }));
        Show("Action, token", done.ContinueWith(t => { }, None));
        Show("Action, scheduler", done.ContinueWith(t => { }, Scheduler));
        Show("Action, options", done.ContinueWith(t => { }, Sync));
        Show("Action, all", done.ContinueWith(t => { }, None, Sync, Scheduler));
        Show("Action state", done.ContinueWith((t, s) => { }, "s1"));
        Show("Action state, token", done.ContinueWith((t, s) => { }, "s2", None));
        Show("Action state, scheduler", done.ContinueWith((t, s) => { }, "s3", Scheduler));
        Show("Action state, options", done.ContinueWith((t, s) => { }, "s4", Sync));
        Show("Action state, all", done.ContinueWith((t, s) => { }, "s5", None, Sync, Scheduler));
        Show("Func", done.ContinueWith(t => "r" + t.Result));
        Show("Func, token", done.ContinueWith(t => "r" + t.Result, None));
        Show("Func, scheduler", done.ContinueWith(t => "r" + t.Result, Scheduler));
        Show("Func, options", done.ContinueWith(t => "r" + t.Result, Sync));
        Show("Func, all", done.ContinueWith(t => "r" + t.Result, None, Sync, Scheduler));
        Show("Func state", done.ContinueWith((t, s) => s + "" + t.Result, "a"));
        Show("Func state, token", done.ContinueWith((t, s) => s + "" + t.Result, "b", None));
        Show("Func state, scheduler", done.ContinueWith((t, s) => s + "" + t.Result, "c", Scheduler));
        Show("Func state, options", done.ContinueWith((t, s) => s + "" + t.Result, "d", Sync));
        Show("Func state, all", done.ContinueWith((t, s) => s + "" + t.Result, "e", None, Sync, Scheduler));
    }

    static void Arguments()
    {
        Console.WriteLine("-- arguments");
        Task done = Task.CompletedTask;
        try
        {
            done.ContinueWith((Action<Task>)null);
        }
        catch (ArgumentNullException exception)
        {
            Console.WriteLine("null action: " + exception.ParamName);
        }
        try
        {
            done.ContinueWith((Func<Task, int>)null);
        }
        catch (ArgumentNullException exception)
        {
            Console.WriteLine("null function: " + exception.ParamName);
        }
        try
        {
            Task.FromResult(1).ContinueWith((Action<Task<int>>)null);
        }
        catch (ArgumentNullException exception)
        {
            Console.WriteLine("null action of Task<int>: " + exception.ParamName);
        }
        try
        {
            done.ContinueWith(t => { }, (TaskScheduler)null);
        }
        catch (ArgumentNullException exception)
        {
            Console.WriteLine("null scheduler: " + exception.ParamName);
        }

        TaskContinuationOptions[] invalid =
        {
            TaskContinuationOptions.ExecuteSynchronously | TaskContinuationOptions.LongRunning,
            TaskContinuationOptions.NotOnCanceled | TaskContinuationOptions.NotOnFaulted | TaskContinuationOptions.NotOnRanToCompletion,
            (TaskContinuationOptions)0x8000,
            (TaskContinuationOptions)0x100000,
        };
        foreach (TaskContinuationOptions options in invalid)
        {
            try
            {
                done.ContinueWith(t => { }, options);
                Console.WriteLine((int)options + ": accepted");
            }
            catch (ArgumentOutOfRangeException exception)
            {
                Console.WriteLine((int)options + ": " + exception.Message);
            }
        }
    }

    static void Options()
    {
        Console.WriteLine("-- NotOn and OnlyOn");
        Task ran = Task.CompletedTask;
        Task faulted = Task.FromException(new InvalidOperationException("boom"));
        Task canceled = Task.FromCanceled(new CancellationToken(true));
        TaskContinuationOptions[] options =
        {
            TaskContinuationOptions.None,
            TaskContinuationOptions.OnlyOnRanToCompletion,
            TaskContinuationOptions.OnlyOnFaulted,
            TaskContinuationOptions.OnlyOnCanceled,
            TaskContinuationOptions.NotOnRanToCompletion,
            TaskContinuationOptions.NotOnFaulted,
            TaskContinuationOptions.NotOnCanceled,
        };
        foreach (TaskContinuationOptions option in options)
        {
            Task[] continuations =
            {
                ran.ContinueWith(t => { }, option),
                faulted.ContinueWith(t => { }, option),
                canceled.ContinueWith(t => { }, option),
            };
            foreach (Task continuation in continuations)
            {
                try
                {
                    continuation.Wait();
                }
                catch (AggregateException)
                {
                }
            }

            Console.WriteLine(option + ": " + continuations[0].Status + " " + continuations[1].Status + " " + continuations[2].Status);
        }

        Task skipped = ran.ContinueWith(t => { }, TaskContinuationOptions.OnlyOnFaulted);
        try
        {
            skipped.Wait();
        }
        catch (AggregateException exception)
        {
            Console.WriteLine("Wait on a skipped continuation: " + exception.InnerException.GetType().Name);
        }
        Console.WriteLine("skipped continuation's Exception is null: " + (skipped.Exception == null));
        Task<int> skippedResult = ran.ContinueWith(t => 5, TaskContinuationOptions.NotOnRanToCompletion);
        try
        {
            Console.WriteLine(skippedResult.Result);
        }
        catch (AggregateException exception)
        {
            Console.WriteLine("Result of a skipped continuation: " + exception.InnerException.GetType().Name);
        }

        Task<string> observes = faulted.ContinueWith(t => t.Exception.InnerException.Message);
        Console.WriteLine("continuation reads the antecedent's exception: " + observes.Result);
        Task<string> throws = ran.ContinueWith<string>(t => throw new FormatException("from continuation"));
        try
        {
            throws.Wait();
        }
        catch (AggregateException exception)
        {
            Console.WriteLine("continuation that throws: " + throws.Status + " " + exception.InnerException.Message);
        }
    }

    static void Synchronous()
    {
        Console.WriteLine("-- ExecuteSynchronously and creation options");
        TaskCompletionSource<int> source = new TaskCompletionSource<int>();
        int completingThread = Thread.CurrentThread.ManagedThreadId;
        int first = 0;
        int second = 0;
        string order = "";
        Task a = source.Task.ContinueWith(t => { first = Thread.CurrentThread.ManagedThreadId; order += "a"; }, Sync);
        Task b = source.Task.ContinueWith(t => { second = Thread.CurrentThread.ManagedThreadId; order += "b"; }, Sync);
        Console.WriteLine("before completion: " + a.Status + " " + b.Status);
        source.SetResult(1);
        Console.WriteLine("after SetResult: " + a.Status + " " + b.Status + ", order " + order);
        Console.WriteLine("ran on the completing thread: " + (first == completingThread && second == completingThread));

        TaskCompletionSource<int> asyncSource = new TaskCompletionSource<int>(TaskCreationOptions.RunContinuationsAsynchronously);
        int asyncThread = 0;
        Task c = asyncSource.Task.ContinueWith(t => asyncThread = Thread.CurrentThread.ManagedThreadId, Sync);
        asyncSource.SetResult(1);
        c.Wait();
        Console.WriteLine("RunContinuationsAsynchronously keeps it off the completing thread: " + (asyncThread != completingThread));

        Task options = Task.CompletedTask.ContinueWith(t => { }, TaskContinuationOptions.PreferFairness | TaskContinuationOptions.DenyChildAttach |
            TaskContinuationOptions.HideScheduler | TaskContinuationOptions.LazyCancellation | Sync);
        options.Wait();
        Console.WriteLine("creation options: " + options.CreationOptions);
        Task longRunning = Task.CompletedTask.ContinueWith(t => { }, TaskContinuationOptions.LongRunning | TaskContinuationOptions.RunContinuationsAsynchronously);
        longRunning.Wait();
        Console.WriteLine("creation options: " + longRunning.CreationOptions);
        Console.WriteLine("continuation of a pending task: " + new TaskCompletionSource<int>().Task.ContinueWith(t => { }).Status);
    }

    static void Cancellation()
    {
        Console.WriteLine("-- cancellation");
        TaskCompletionSource<int> source = new TaskCompletionSource<int>();
        CancellationTokenSource cts = new CancellationTokenSource();
        bool ran = false;
        Task continuation = source.Task.ContinueWith(t => ran = true, cts.Token, Sync, Scheduler);
        cts.Cancel();
        Console.WriteLine("canceled before the antecedent completes: " + continuation.Status);
        source.SetResult(1);
        Console.WriteLine("ran after the antecedent completed: " + ran);

        TaskCompletionSource<int> lazySource = new TaskCompletionSource<int>();
        CancellationTokenSource lazyCts = new CancellationTokenSource();
        Task lazy = lazySource.Task.ContinueWith(t => { }, lazyCts.Token, TaskContinuationOptions.LazyCancellation | Sync, Scheduler);
        lazyCts.Cancel();
        Console.WriteLine("LazyCancellation waits for the antecedent: " + lazy.Status);
        lazySource.SetResult(1);
        Console.WriteLine("then: " + lazy.Status);

        CancellationTokenSource early = new CancellationTokenSource();
        early.Cancel();
        Task precanceled = Task.CompletedTask.ContinueWith(t => { }, early.Token);
        Console.WriteLine("token canceled before ContinueWith: " + precanceled.Status);
        try
        {
            precanceled.Wait();
        }
        catch (AggregateException exception)
        {
            TaskCanceledException tce = (TaskCanceledException)exception.InnerException;
            Console.WriteLine("Wait throws TaskCanceledException for the task: " + (tce.Task == precanceled));
        }

        CancellationTokenSource inside = new CancellationTokenSource();
        Task<int> acknowledges = Task.CompletedTask.ContinueWith<int>(t =>
        {
            inside.Cancel();
            inside.Token.ThrowIfCancellationRequested();
            return 1;
        }, inside.Token);
        try
        {
            acknowledges.Wait();
        }
        catch (AggregateException)
        {
        }
        Console.WriteLine("OperationCanceledException for its own token: " + acknowledges.Status);
        Task<int> other = Task.CompletedTask.ContinueWith<int>(t => throw new OperationCanceledException(new CancellationToken(true)));
        try
        {
            other.Wait();
        }
        catch (AggregateException)
        {
        }
        Console.WriteLine("OperationCanceledException for another token: " + other.Status);
    }

    static void Children()
    {
        Console.WriteLine("-- attached children");
        ManualResetEvent release = new ManualResetEvent(false);
        Task child = null;
        Task parent = Task.Factory.StartNew(() =>
        {
            child = Task.Factory.StartNew(() => release.WaitOne(), TaskCreationOptions.AttachedToParent);
        });
        while (child == null || parent.Status != TaskStatus.WaitingForChildrenToComplete)
        {
            Thread.Sleep(1);
        }
        Console.WriteLine("parent waits for its child: " + parent.Status);
        release.Set();
        parent.Wait();
        Console.WriteLine("then: " + parent.Status + ", child " + child.Status);

        Task failing = Task.Factory.StartNew(() =>
        {
            Task.Factory.StartNew(() => throw new InvalidOperationException("child 1"), TaskCreationOptions.AttachedToParent);
            Task.Factory.StartNew(() => { }, TaskCreationOptions.AttachedToParent).ContinueWith(t => throw new FormatException("child 2"), TaskContinuationOptions.AttachedToParent);
        });
        try
        {
            failing.Wait();
        }
        catch (AggregateException exception)
        {
            Console.WriteLine("parent of failing children: " + failing.Status + ", " + exception.InnerExceptions.Count + " exception");
            AggregateException inner = exception.Flatten();
            Console.WriteLine("flattened: " + inner.InnerExceptions.Count);
        }

        Task observing = Task.Factory.StartNew(() =>
        {
            Task observed = Task.Factory.StartNew(() => throw new InvalidOperationException("observed"), TaskCreationOptions.AttachedToParent);
            try
            {
                observed.Wait();
            }
            catch (AggregateException)
            {
            }
        });
        observing.Wait();
        Console.WriteLine("parent that waited for its failing child: " + observing.Status);

        Task denying = Task.Factory.StartNew(() =>
        {
            Task.Factory.StartNew(() => throw new InvalidOperationException("detached"), TaskCreationOptions.AttachedToParent);
        }, TaskCreationOptions.DenyChildAttach);
        denying.Wait();
        Console.WriteLine("DenyChildAttach parent: " + denying.Status);

        Task ran = Task.Run(() =>
        {
            Task.Factory.StartNew(() => throw new InvalidOperationException("detached"), TaskCreationOptions.AttachedToParent);
        });
        ran.Wait();
        Console.WriteLine("Task.Run parent denies attachment: " + ran.Status);
    }

    static void Main()
    {
        TaskFamilies();
        ResultFamilies();
        Arguments();
        Options();
        Synchronous();
        Cancellation();
        Children();
    }
}

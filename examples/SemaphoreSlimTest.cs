using System;
using System.Threading;
using System.Threading.Tasks;

// SemaphoreSlim: argument validation, counts, blocking and asynchronous waits (FIFO order, timeouts, cancellation),
// AvailableWaitHandle, disposal and mutual exclusion under contention; the validation of Semaphore and Task.Delay.
public static class SemaphoreSlimTest
{
    private static void Try(string name, Action action)
    {
        try
        {
            action();
            Console.WriteLine(name + ": ok");
        }
        catch (Exception e)
        {
            ArgumentException argument = e as ArgumentException;
            Console.WriteLine(name + ": " + e.GetType().FullName + ": " + e.Message + (argument != null ? " [" + argument.ParamName + "]" : ""));
        }
    }

    private static string Describe(Task task)
    {
        try
        {
            task.Wait();
            Task<bool> withResult = task as Task<bool>;
            return task.Status + (withResult != null ? " " + withResult.Result : "");
        }
        catch (AggregateException e)
        {
            return task.Status + " " + e.InnerException.GetType().FullName + ": " + e.InnerException.Message;
        }
    }

    private static void Validation()
    {
        Console.WriteLine("-- validation");
        Try("ctor(-1)", () => new SemaphoreSlim(-1));
        Try("ctor(2, 1)", () => new SemaphoreSlim(2, 1));
        Try("ctor(0, 0)", () => new SemaphoreSlim(0, 0));
        Try("ctor(-1, 0)", () => new SemaphoreSlim(-1, 0));
        SemaphoreSlim semaphore = new SemaphoreSlim(1, 2);
        Try("Release(0)", () => semaphore.Release(0));
        Try("Release(2) over the maximum", () => semaphore.Release(2));
        Console.WriteLine("count after the failed release: " + semaphore.CurrentCount);
        Try("Wait(-5, None)", () => semaphore.Wait(-5, CancellationToken.None));
        Try("Wait(TimeSpan -2 ms)", () => semaphore.Wait(TimeSpan.FromMilliseconds(-2)));
        Try("WaitAsync(-2, None)", () => semaphore.WaitAsync(-2, CancellationToken.None));
        Try("WaitAsync(TimeSpan -2 ms)", () => semaphore.WaitAsync(TimeSpan.FromMilliseconds(-2)));
        Console.WriteLine("count after the rejected waits: " + semaphore.CurrentCount);

        // Wait(int) alone does not validate: a timeout below -1 counts as elapsed.
        Console.WriteLine("Wait(-2) with a count: " + new SemaphoreSlim(1).Wait(-2));
        Console.WriteLine("Wait(-2) without a count: " + new SemaphoreSlim(0).Wait(-2));
        Console.WriteLine("Wait(TimeSpan.MaxValue) with a count: " + new SemaphoreSlim(1).Wait(TimeSpan.MaxValue));
        Console.WriteLine("Wait(0.5 ms) without a count: " + new SemaphoreSlim(0).Wait(TimeSpan.FromMilliseconds(0.5)));

        // WaitAsync outside the range of a timer faults the returned task, and the waiter stays queued.
        SemaphoreSlim empty = new SemaphoreSlim(0);
        Console.WriteLine("WaitAsync(-2) without a count: " + Describe(empty.WaitAsync(-2)));
        Console.WriteLine("WaitAsync(TimeSpan.MaxValue) without a count: " + Describe(empty.WaitAsync(TimeSpan.MaxValue)));
        Console.WriteLine("WaitAsync(4294967295 ms) without a count: " + Describe(empty.WaitAsync(TimeSpan.FromMilliseconds(4294967295))));
        Console.WriteLine("Release with three abandoned waiters returns " + empty.Release(3) + ", count " + empty.CurrentCount);
        Console.WriteLine("WaitAsync(TimeSpan.MaxValue) with a count: " + Describe(new SemaphoreSlim(1).WaitAsync(TimeSpan.MaxValue)));
        Console.WriteLine("WaitAsync(-1.5 ms) is infinite: " + new SemaphoreSlim(0).WaitAsync(TimeSpan.FromMilliseconds(-1.5)).Status);
    }

    private static void Counts()
    {
        Console.WriteLine("-- counts");
        SemaphoreSlim semaphore = new SemaphoreSlim(2, 3);
        Console.WriteLine("Wait(0): " + semaphore.Wait(0) + ", count " + semaphore.CurrentCount);
        Console.WriteLine("Wait(TimeSpan.Zero): " + semaphore.Wait(TimeSpan.Zero) + ", count " + semaphore.CurrentCount);
        Console.WriteLine("Wait(0) on zero: " + semaphore.Wait(0) + ", count " + semaphore.CurrentCount);
        Console.WriteLine("Wait(30) on zero: " + semaphore.Wait(30) + ", count " + semaphore.CurrentCount);
        Console.WriteLine("Release() returns " + semaphore.Release() + ", count " + semaphore.CurrentCount);
        Console.WriteLine("Release(2) returns " + semaphore.Release(2) + ", count " + semaphore.CurrentCount);
        Try("Release() at the maximum", () => semaphore.Release());
        Console.WriteLine("WaitAsync() with a count: " + Describe(semaphore.WaitAsync()) + ", count " + semaphore.CurrentCount);
        Console.WriteLine("WaitAsync(0) with a count: " + Describe(semaphore.WaitAsync(0)) + ", count " + semaphore.CurrentCount);
        Console.WriteLine("WaitAsync(TimeSpan.Zero) with a count: " + Describe(semaphore.WaitAsync(TimeSpan.Zero)) + ", count " + semaphore.CurrentCount);
        Console.WriteLine("WaitAsync(0) on zero: " + Describe(semaphore.WaitAsync(0)) + ", count " + semaphore.CurrentCount);
        Console.WriteLine("same completed task for true: " + ReferenceEquals(new SemaphoreSlim(1).WaitAsync(5), new SemaphoreSlim(1).WaitAsync(5)));

        SemaphoreSlim unbounded = new SemaphoreSlim(0);
        Console.WriteLine("unbounded Release(int.MaxValue) returns " + unbounded.Release(int.MaxValue) + ", count " + unbounded.CurrentCount);
        Try("unbounded Release() past int.MaxValue", () => unbounded.Release());
    }

    private static void Canceled()
    {
        Console.WriteLine("-- canceled tokens");
        CancellationTokenSource canceled = new CancellationTokenSource();
        canceled.Cancel();
        SemaphoreSlim semaphore = new SemaphoreSlim(1);
        Try("Wait(canceled)", () => semaphore.Wait(canceled.Token));
        Try("Wait(0, canceled)", () => semaphore.Wait(0, canceled.Token));
        Console.WriteLine("count after the canceled waits: " + semaphore.CurrentCount);
        Console.WriteLine("WaitAsync(canceled): " + Describe(semaphore.WaitAsync(canceled.Token)));
        Console.WriteLine("WaitAsync(0, canceled): " + Describe(semaphore.WaitAsync(0, canceled.Token)));
        Console.WriteLine("count after the canceled asynchronous waits: " + semaphore.CurrentCount);
    }

    private static void Blocking()
    {
        Console.WriteLine("-- blocking waits");
        SemaphoreSlim semaphore = new SemaphoreSlim(0);
        bool acquired = false;
        Thread waiter = new Thread(() => acquired = semaphore.Wait(10000));
        waiter.Start();
        Thread.Sleep(20);
        semaphore.Release();
        waiter.Join();
        Console.WriteLine("blocked waiter acquired: " + acquired + ", count " + semaphore.CurrentCount);

        CancellationTokenSource source = new CancellationTokenSource();
        string outcome = null;
        Thread canceledWaiter = new Thread(() =>
        {
            try
            {
                semaphore.Wait(source.Token);
                outcome = "acquired";
            }
            catch (OperationCanceledException e)
            {
                outcome = e.GetType().FullName + ", token matches: " + (e.CancellationToken == source.Token);
            }
        });
        canceledWaiter.Start();
        Thread.Sleep(20);
        source.Cancel();
        canceledWaiter.Join();
        Console.WriteLine("canceled blocked waiter: " + outcome + ", count " + semaphore.CurrentCount);

        Thread timedWaiter = new Thread(() => acquired = semaphore.Wait(TimeSpan.FromMilliseconds(30)));
        timedWaiter.Start();
        timedWaiter.Join();
        Console.WriteLine("timed blocked waiter acquired: " + acquired);
    }

    private static void Asynchronous()
    {
        Console.WriteLine("-- asynchronous waits");
        SemaphoreSlim semaphore = new SemaphoreSlim(0);
        Task first = semaphore.WaitAsync();
        Task<bool> second = semaphore.WaitAsync(10000);
        CancellationTokenSource source = new CancellationTokenSource();
        Task third = semaphore.WaitAsync(source.Token);
        Task<bool> fourth = semaphore.WaitAsync(TimeSpan.FromSeconds(10), source.Token);
        Console.WriteLine("queued: " + first.Status + " " + second.Status + " " + third.Status + " " + fourth.Status);

        Console.WriteLine("Release() returns " + semaphore.Release() + ", count " + semaphore.CurrentCount);
        Console.WriteLine("after one release: " + first.Status + " " + second.Status);
        Console.WriteLine("Release() returns " + semaphore.Release() + ", count " + semaphore.CurrentCount);
        Console.WriteLine("second: " + Describe(second));

        source.Cancel();
        Console.WriteLine("third: " + Describe(third));
        Console.WriteLine("fourth: " + Describe(fourth));
        Console.WriteLine("Release() after the cancellations returns " + semaphore.Release() + ", count " + semaphore.CurrentCount);

        Task<bool> timed = new SemaphoreSlim(0).WaitAsync(30);
        Console.WriteLine("timed out: " + Describe(timed));
        SemaphoreSlim afterTimeout = new SemaphoreSlim(0);
        Console.WriteLine("timed out with TimeSpan: " + Describe(afterTimeout.WaitAsync(TimeSpan.FromMilliseconds(30))));
        Console.WriteLine("Release() after the timeout returns " + afterTimeout.Release() + ", count " + afterTimeout.CurrentCount);

        // Release(n) completes the oldest waiters, the rest of the count stays.
        SemaphoreSlim batch = new SemaphoreSlim(0);
        Task[] waiters = { batch.WaitAsync(), batch.WaitAsync(), batch.WaitAsync() };
        Console.WriteLine("Release(2) returns " + batch.Release(2) + ", count " + batch.CurrentCount);
        Console.WriteLine("batch: " + waiters[0].Status + " " + waiters[1].Status + " " + waiters[2].Status);
        Console.WriteLine("Release(3) returns " + batch.Release(3) + ", count " + batch.CurrentCount);
        Console.WriteLine("batch: " + waiters[2].Status);

        // The continuation of a waiter never runs inside Release.
        SemaphoreSlim inline = new SemaphoreSlim(0);
        int releasingThread = Environment.CurrentManagedThreadId;
        Task<bool> continuation = inline.WaitAsync().ContinueWith(task => Environment.CurrentManagedThreadId == releasingThread);
        inline.Release();
        Console.WriteLine("continuation ran on the releasing thread: " + continuation.Result);
    }

    private static void Handle()
    {
        Console.WriteLine("-- AvailableWaitHandle");
        SemaphoreSlim semaphore = new SemaphoreSlim(1);
        WaitHandle handle = semaphore.AvailableWaitHandle;
        Console.WriteLine("same handle: " + ReferenceEquals(handle, semaphore.AvailableWaitHandle));
        Console.WriteLine("signaled with a count: " + handle.WaitOne(0));
        semaphore.Wait();
        Console.WriteLine("signaled at zero: " + handle.WaitOne(0));
        Console.WriteLine("count after WaitOne: " + semaphore.CurrentCount);
        semaphore.Release(2);
        Console.WriteLine("signaled after Release(2): " + handle.WaitOne(0));
        Console.WriteLine("WaitAsync: " + Describe(semaphore.WaitAsync()) + ", signaled: " + handle.WaitOne(0));
        Console.WriteLine("WaitAsync: " + Describe(semaphore.WaitAsync()) + ", signaled: " + handle.WaitOne(0));
        Console.WriteLine("created at zero: " + new SemaphoreSlim(0).AvailableWaitHandle.WaitOne(0));
    }

    private static void Disposed()
    {
        Console.WriteLine("-- disposal");
        SemaphoreSlim semaphore = new SemaphoreSlim(1);
        semaphore.Dispose();
        Try("Wait()", () => semaphore.Wait());
        Try("Wait(0)", () => semaphore.Wait(0));
        Try("WaitAsync()", () => semaphore.WaitAsync());
        Try("Release()", () => semaphore.Release());
        Try("AvailableWaitHandle", () => { WaitHandle handle = semaphore.AvailableWaitHandle; });
        Console.WriteLine("CurrentCount: " + semaphore.CurrentCount);
        Try("Dispose() again", () => semaphore.Dispose());
    }

    // state[0] counts the holders inside, state[1] the most seen at once.
    private static void Enter(int[] state)
    {
        lock (state)
        {
            state[0]++;
            if (state[0] > state[1])
            {
                state[1] = state[0];
            }
        }
    }

    private static void Leave(int[] state)
    {
        lock (state)
        {
            state[0]--;
        }
    }

    private static async Task<int> Worker(SemaphoreSlim semaphore, int[] state, int rounds)
    {
        int done = 0;
        for (int i = 0; i < rounds; i++)
        {
            await semaphore.WaitAsync().ConfigureAwait(false);
            Enter(state);
            if (i % 3 == 0)
            {
                await Task.Yield();
            }
            Leave(state);
            semaphore.Release();
            done++;
        }
        return done;
    }

    private static void Contention()
    {
        Console.WriteLine("-- contention");
        const int limit = 3;
        SemaphoreSlim semaphore = new SemaphoreSlim(limit, limit);
        int[] state = new int[2];
        Task<int>[] workers = new Task<int>[8];
        for (int i = 0; i < workers.Length; i++)
        {
            workers[i] = Task.Run(() => Worker(semaphore, state, 50));
        }

        int blockingRounds = 0;
        Thread[] threads = new Thread[3];
        for (int i = 0; i < threads.Length; i++)
        {
            threads[i] = new Thread(() =>
            {
                for (int round = 0; round < 50; round++)
                {
                    semaphore.Wait();
                    Enter(state);
                    Leave(state);
                    semaphore.Release();
                    Interlocked.Increment(ref blockingRounds);
                }
            });
            threads[i].Start();
        }

        int asyncRounds = 0;
        foreach (Task<int> worker in workers)
        {
            asyncRounds += worker.Result;
        }
        foreach (Thread thread in threads)
        {
            thread.Join();
        }

        Console.WriteLine("rounds: " + asyncRounds + " asynchronous, " + blockingRounds + " blocking");
        Console.WriteLine("never more than the limit inside: " + (state[1] <= limit));
        Console.WriteLine("count at the end: " + semaphore.CurrentCount);
    }

    private static void SemaphoreAndDelay()
    {
        Console.WriteLine("-- Semaphore and Task.Delay");
        Try("Semaphore(-1, 1)", () => new Semaphore(-1, 1));
        Try("Semaphore(0, 0)", () => new Semaphore(0, 0));
        Try("Semaphore(2, 1)", () => new Semaphore(2, 1));
        Semaphore semaphore = new Semaphore(0, 1);
        Try("Semaphore.Release(0)", () => semaphore.Release(0));
        Try("Semaphore.Release(2)", () => semaphore.Release(2));
        Console.WriteLine("Semaphore.Release() returns " + semaphore.Release());
        Try("Semaphore.Release() at the maximum", () => semaphore.Release());
        Try("new SemaphoreFullException(null)", () => { throw new SemaphoreFullException(null); });
        Console.WriteLine("SemaphoreFullException HResult: " + new SemaphoreFullException().HResult.ToString("X8"));

        Try("Task.Delay(-2)", () => Task.Delay(-2));
        Try("Task.Delay(TimeSpan -2 ms)", () => Task.Delay(TimeSpan.FromMilliseconds(-2)));
        Try("Task.Delay(4294967295 ms)", () => Task.Delay(TimeSpan.FromMilliseconds(4294967295)));
        CancellationTokenSource source = new CancellationTokenSource();
        Task longDelay = Task.Delay(TimeSpan.FromMilliseconds(3e9), source.Token);
        Console.WriteLine("Task.Delay(3e9 ms): " + longDelay.Status);
        source.Cancel();
        Console.WriteLine("after the cancellation: " + Describe(longDelay));
    }

    public static void Main()
    {
        Validation();
        Counts();
        Canceled();
        Blocking();
        Asynchronous();
        Handle();
        Disposed();
        Contention();
        SemaphoreAndDelay();
    }
}

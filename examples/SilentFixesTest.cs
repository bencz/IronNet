using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;
using System.Threading;
using System.Threading.Tasks;

// Fixes of values that used to be silently wrong, against .NET: Task.Result and Wait wrap failures, an
// OperationCanceledException that does not match the task's token faults it, LINQ Sum checks overflow and OrderBy
// computes each key once, reflection access predicates, Version equality and ordering, the default (main thread
// too) and the validation of Thread.Priority (dead threads included), and the argument check of GC.Collect(int).
class SilentFixesTest
{
    protected void ProtectedMethod() { }
    internal void InternalMethod() { }
    protected internal void ProtectedInternalMethod() { }
    private protected void PrivateProtectedMethod() { }
    public void PublicMethod() { }
    internal int InternalField = 3;
    protected int ProtectedField = 4;
    public readonly int ReadOnlyField = 1;
    public const int Constant = 2;

    static void Main()
    {
        Task<int> faulted = Task.FromException<int>(new InvalidOperationException("boom"));
        try { int r = faulted.Result; } catch (Exception e) { Console.WriteLine(e.GetType().Name + " -> " + e.InnerException.GetType().Name); }
        try { faulted.Wait(); } catch (Exception e) { Console.WriteLine(e.GetType().Name + " -> " + e.InnerException.Message); }
        try { faulted.GetAwaiter().GetResult(); } catch (Exception e) { Console.WriteLine(e.GetType().Name); }

        Task oce = new Task(() => { throw new OperationCanceledException(); });
        oce.Start();
        try { oce.Wait(); } catch (AggregateException) { }
        Console.WriteLine(oce.Status);

        CancellationTokenSource cts = new CancellationTokenSource();
        Task matching = new Task(() => { cts.Cancel(); cts.Token.ThrowIfCancellationRequested(); }, cts.Token);
        matching.Start();
        try { matching.Wait(); } catch (AggregateException e) { Console.WriteLine(e.InnerException.GetType().Name); }
        Console.WriteLine(matching.Status);

        Task done = Task.Run(() => 5);
        done.Wait();
        done.Dispose();
        done.Wait();
        Console.WriteLine("wait after dispose ok");

        try { Console.WriteLine(new[] { int.MaxValue, 1 }.Sum()); } catch (OverflowException e) { Console.WriteLine(e.GetType().Name); }
        try { Console.WriteLine(new[] { "a", "b" }.Sum(s => int.MaxValue)); } catch (OverflowException e) { Console.WriteLine(e.GetType().Name); }
        int calls = 0;
        int[] numbers = { 5, 3, 8, 1, 9, 2, 7, 4 };
        Console.WriteLine(string.Join(",", numbers.OrderBy(n => { calls++; return n % 3; }).ThenByDescending(n => n)) + " calls=" + calls);
        Console.WriteLine(string.Join(",", new[] { "bb", "a", "ccc", "dd" }.OrderByDescending(s => s.Length).ThenBy(s => s)));
        Console.WriteLine(new int[0].OrderBy(n => n).Count());

        Type t = typeof(SilentFixesTest);
        BindingFlags all = BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance;
        foreach (string name in new[] { "ProtectedMethod", "InternalMethod", "ProtectedInternalMethod", "PrivateProtectedMethod", "PublicMethod" })
        {
            MethodInfo m = t.GetMethod(name, all);
            Console.WriteLine(name + " public=" + m.IsPublic + " private=" + m.IsPrivate + " family=" + m.IsFamily + " assembly=" + m.IsAssembly +
                              " famOrAssem=" + m.IsFamilyOrAssembly + " famAndAssem=" + m.IsFamilyAndAssembly + " hideBySig=" + m.IsHideBySig);
        }
        foreach (string name in new[] { "InternalField", "ProtectedField", "ReadOnlyField", "Constant" })
        {
            FieldInfo f = t.GetField(name, all | BindingFlags.Static);
            Console.WriteLine(name + " public=" + f.IsPublic + " private=" + f.IsPrivate + " family=" + f.IsFamily + " assembly=" + f.IsAssembly +
                              " initOnly=" + f.IsInitOnly + " literal=" + f.IsLiteral + " static=" + f.IsStatic);
        }

        Version v12 = new Version(1, 2);
        Console.WriteLine(v12.Equals(new Version(1, 2)) + " " + (v12 == new Version("1.2")) + " " + (v12 < new Version(1, 2, 0)) + " " + v12.CompareTo(new Version(1, 10)) + " " +
                          new Version(1, 2, 3, 4).ToString(2) + " " + Version.Parse(" 3.4.5 ") + " " + v12.Build + " " + new Version(1, 2, 3, 0x10005).MinorRevision);
        try { Version.Parse("1"); } catch (ArgumentException e) { Console.WriteLine(e.Message); }
        try { Version.Parse("1.-2"); } catch (ArgumentOutOfRangeException e) { Console.WriteLine(e.Message); }
        try { v12.ToString(3); } catch (ArgumentException e) { Console.WriteLine(e.Message); }
        Console.WriteLine(Version.TryParse("1.x", out Version bad) + " " + (bad == null));

        Console.WriteLine(Thread.CurrentThread.Priority);
        Thread thread = new Thread(() => { });
        Console.WriteLine(thread.Priority);
        thread.Priority = ThreadPriority.Highest;
        Console.WriteLine(thread.Priority);
        try { thread.Priority = (ThreadPriority)9; } catch (ArgumentOutOfRangeException e) { Console.WriteLine(e.Message + " " + (e.ParamName == null)); }
        try { GC.Collect(-1); } catch (ArgumentOutOfRangeException e) { Console.WriteLine(e.Message); }
        thread.Start();
        thread.Join();
        try { thread.Priority = ThreadPriority.Lowest; } catch (ThreadStateException e) { Console.WriteLine(e.Message); }
        try { Console.WriteLine(thread.Priority); } catch (ThreadStateException e) { Console.WriteLine(e.Message); }
        try { thread.Priority = (ThreadPriority)9; } catch (ThreadStateException e) { Console.WriteLine(e.Message); }
    }
}

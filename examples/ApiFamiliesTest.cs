using System;
using System.Collections.Generic;
using System.Threading;
using System.Threading.Tasks;
// Overload families completed against .NET: Type.GetProperty by return and index types (with the ambiguity message and
// PropertyInfo.ToString), Monitor.TryEnter/Wait with TimeSpan and lockTaken, Thread.Join(TimeSpan), and
// Task.WhenAll/WhenAny over IEnumerable.
class Indexed { public int this[int i] => i; public string this[string s] => s; public int Number { get; set; } public static string Static => "s"; }
class ApiFamiliesTest {
    static void T(string l, Func<object> f) { try { Console.WriteLine(l + ": " + (f() ?? "null")); } catch (Exception e) { Console.WriteLine(l + ": " + e.GetType().Name + ": " + e.Message); } }
    static void Main() {
        T("prop int", () => typeof(Indexed).GetProperty("Number", typeof(int)));
        T("prop wrong type", () => typeof(Indexed).GetProperty("Number", typeof(long)));
        T("prop object type", () => typeof(Indexed).GetProperty("Number", typeof(object)));
        T("indexer int", () => typeof(Indexed).GetProperty("Item", new[] { typeof(int) }).PropertyType);
        T("indexer string", () => typeof(Indexed).GetProperty("Item", typeof(string), new[] { typeof(string) }).PropertyType);
        T("indexer ambiguous", () => typeof(Indexed).GetProperty("Item"));
        T("indexer none", () => typeof(Indexed).GetProperty("Item", new[] { typeof(long) }));
        T("indexer null types", () => typeof(Indexed).GetProperty("Item", (Type[])null));
        T("indexer null elem", () => typeof(Indexed).GetProperty("Item", new Type[] { null }));
        T("static prop", () => typeof(Indexed).GetProperty("Static", new Type[0]));
        T("empty types", () => Type.EmptyTypes.Length);
        object o = new object();
        bool taken = false;
        Monitor.TryEnter(o, 10, ref taken); Console.WriteLine(taken);
        T("taken again", () => { Monitor.TryEnter(o, TimeSpan.FromMilliseconds(5), ref taken); return taken; });
        Monitor.Exit(o);
        T("enter taken", () => { bool t = true; Monitor.Enter(o, ref t); return t; });
        T("bad timespan", () => Monitor.TryEnter(o, TimeSpan.FromMilliseconds(-2)));
        lock (o) { Console.WriteLine(Monitor.Wait(o, 10, false) + " " + Monitor.Wait(o, TimeSpan.FromMilliseconds(10)) + " " + Monitor.Wait(o, TimeSpan.Zero, true)); }
        Thread th = new Thread(() => Thread.Sleep(30)); th.Start();
        Console.WriteLine(th.Join(TimeSpan.FromSeconds(5)));
        T("join bad", () => th.Join(TimeSpan.FromMilliseconds(-5)));
        var list = new List<Task<int>> { Task.FromResult(1), Task.FromResult(2) };
        Console.WriteLine(string.Join(",", Task.WhenAll(list).Result) + " " + Task.WhenAny(list).Result.Result + " " + Task.WhenAll((IEnumerable<Task>)list).IsCompleted + " " + (Task.WhenAny((IEnumerable<Task>)list).Result != null));
        T("whenany empty", () => Task.WhenAny(new List<Task>()));
        T("whenall null elem", () => Task.WhenAll(new List<Task> { null }));
        T("whenall null", () => Task.WhenAll((IEnumerable<Task>)null));
    }
}

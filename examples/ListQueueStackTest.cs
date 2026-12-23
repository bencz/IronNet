using System;
using System.Collections;
using System.Collections.Generic;
using System.Collections.ObjectModel;

// List<T>, Queue<T>, Stack<T> and HashSet<T> (ported from .NET) against .NET: the whole member families, capacity
// growth, the non-generic interfaces, enumerator invalidation and the messages of invalid calls.
class ListQueueStackTest
{
    static string S<T>(IEnumerable<T> seq) => "[" + string.Join(",", seq) + "]";

    static void Try(string label, Func<object> f)
    {
        try
        {
            object r = f();
            Console.WriteLine(label + ": " + (r == null ? "null" : r.ToString()));
        }
        catch (Exception e)
        {
            Console.WriteLine(label + ": " + e.GetType().Name + ": " + e.Message);
        }
    }

    static void Main()
    {
        Console.WriteLine("-- List");
        List<int> list = new List<int>();
        Console.WriteLine(list.Capacity);
        for (int i = 0; i < 9; i++)
        {
            list.Add(i * 3 % 7);
            Console.Write(list.Capacity + " ");
        }
        Console.WriteLine();
        Console.WriteLine(S(list) + " " + list.IndexOf(6) + " " + list.IndexOf(6, 4) + " " + list.IndexOf(6, 4, 2) + " " + list.LastIndexOf(6) + " " + list.LastIndexOf(6, 5) + " " + list.LastIndexOf(6, 5, 2));
        Console.WriteLine(list.FindIndex(x => x > 4) + " " + list.FindIndex(3, x => x > 4) + " " + list.FindIndex(3, 2, x => x > 4) + " " + list.FindLastIndex(x => x > 4) + " " + list.FindLastIndex(4, x => x > 4) + " " + list.FindLastIndex(4, 2, x => x > 4));
        Console.WriteLine(list.Find(x => x > 4) + " " + list.FindLast(x => x < 2) + " " + S(list.FindAll(x => x % 2 == 0)) + " " + list.Exists(x => x == 5) + " " + list.TrueForAll(x => x < 7));
        Console.WriteLine(S(list.GetRange(2, 3)) + " " + S(list.ConvertAll(x => "v" + x)) + " " + S(list.AsReadOnly()));
        int[] target = new int[5];
        list.CopyTo(1, target, 2, 3);
        Console.WriteLine(S(target));
        list.InsertRange(1, new[] { 100, 101 });
        list.RemoveRange(4, 2);
        list.Reverse(0, 3);
        Console.WriteLine(S(list) + " " + list.RemoveAll(x => x > 50) + " " + S(list));
        list.Sort((a, b) => b.CompareTo(a));
        Console.WriteLine(S(list) + " " + list.BinarySearch(3, Comparer<int>.Create((a, b) => b.CompareTo(a))));
        list.ForEach(x => Console.Write(x));
        Console.WriteLine();
        list.TrimExcess();
        Console.WriteLine(list.Capacity + " " + list.Count);
        Try("IndexOf range", () => list.IndexOf(1, 2, 10));
        Try("LastIndexOf range", () => list.LastIndexOf(1, 10));
        Try("GetRange", () => list.GetRange(5, 10));
        Try("CopyTo", () => { list.CopyTo(0, new int[2], 0, 5); return null; });
        Try("Insert", () => { list.Insert(100, 1); return null; });
        Try("RemoveAt", () => { list.RemoveAt(-1); return null; });
        Try("Indexer", () => list[99]);
        Try("Capacity", () => { list.Capacity = 1; return null; });
        Try("ctor", () => new List<int>(-1));
        Try("FindIndex", () => list.FindIndex(1, 99, x => true));
        Try("FindLastIndex", () => list.FindLastIndex(99, x => true));
        Try("modified", () => { foreach (int x in list) list[0] = 1; return "ok"; });
        Try("modified add", () => { foreach (int x in list) list.Add(1); return null; });
        IList ilist = new List<string> { "a" };
        Console.WriteLine(ilist.Add("b") + " " + ilist.Contains("b") + " " + ilist.IndexOf("z") + " " + ilist.IsFixedSize + " " + ilist.IsReadOnly + " " + ilist.Count);
        Try("IList wrong type", () => ilist.Add(5));
        Try("IList null for value type", () => ((IList)new List<int>()).Add(null));
        ICollection ic = new List<int> { 1, 2 };
        object[] objs = new object[3];
        ic.CopyTo(objs, 1);
        Console.WriteLine(objs[1] + "," + objs[2] + " " + ic.IsSynchronized + " " + (ic.SyncRoot == ic));
        IEnumerator<int> empty = ((IEnumerable<int>)new List<int>()).GetEnumerator();
        Try("empty Current", () => ((IEnumerator)empty).Current);
        IEnumerator<int> en = new List<int> { 7 }.GetEnumerator();
        en.MoveNext();
        en.MoveNext();
        Console.WriteLine(en.Current);

        Console.WriteLine("-- Queue");
        Queue<int> queue = new Queue<int>(new[] { 1, 2, 3 });
        queue.Enqueue(4);
        Console.WriteLine(queue.Dequeue() + " " + queue.Peek() + " " + S(queue) + " " + queue.Count + " " + queue.Contains(3) + " " + S(queue.ToArray()));
        for (int i = 10; i < 20; i++)
        {
            queue.Enqueue(i);
            queue.Dequeue();
        }
        Console.WriteLine(S(queue));
        queue.TrimExcess();
        Try("Dequeue empty", () => new Queue<int>().Dequeue());
        Try("Peek empty", () => new Queue<string>().Peek());
        Try("modified", () => { foreach (int x in queue) queue.Enqueue(1); return null; });
        int[] qa = new int[queue.Count + 1];
        queue.CopyTo(qa, 1);
        Console.WriteLine(S(qa));
        Try("CopyTo", () => { queue.CopyTo(new int[1], 0); return null; });
        queue.Clear();
        Console.WriteLine(queue.Count);

        Console.WriteLine("-- Stack");
        Stack<string> stack = new Stack<string>(new[] { "a", "b" });
        stack.Push("c");
        Console.WriteLine(stack.Pop() + " " + stack.Peek() + " " + S(stack) + " " + stack.Count + " " + stack.Contains("a") + " " + S(stack.ToArray()));
        Try("Pop empty", () => new Stack<int>().Pop());
        Try("Peek empty", () => new Stack<int>().Peek());
        Try("modified", () => { foreach (string x in stack) stack.Push("z"); return null; });
        string[] sa = new string[4];
        stack.CopyTo(sa, 1);
        Console.WriteLine(S(sa));
        stack.TrimExcess();
        stack.Clear();
        Console.WriteLine(stack.Count);

        Console.WriteLine("-- HashSet");
        HashSet<string> hs = new HashSet<string>(new[] { "b", "a", "c" }, StringComparer.OrdinalIgnoreCase);
        Console.WriteLine(hs.Add("A") + " " + hs.Count + " " + hs.Contains("C") + " " + hs.RemoveWhere(s => s == "b") + " " + hs.Count + " " + (hs.Comparer == StringComparer.OrdinalIgnoreCase));
        HashSet<int> h1 = new HashSet<int> { 1, 2, 3 };
        HashSet<int> h2 = new HashSet<int> { 3, 4 };
        h1.SymmetricExceptWith(h2);
        Console.WriteLine(S(SortedCopy(h1)) + " " + h1.Overlaps(h2) + " " + h1.IsSubsetOf(new[] { 1, 2, 4, 5 }) + " " + h1.IsProperSupersetOf(new[] { 1 }) + " " + h1.SetEquals(new[] { 4, 2, 1, 1 }));
        IEqualityComparer<HashSet<int>> setComparer = HashSet<int>.CreateSetComparer();
        Console.WriteLine(setComparer.Equals(new HashSet<int> { 1, 2 }, new HashSet<int> { 2, 1 }) + " " + setComparer.Equals(new HashSet<int> { 1 }, null) + " " + (setComparer.GetHashCode(new HashSet<int> { 1, 2 }) == setComparer.GetHashCode(new HashSet<int> { 2, 1 })));
        int[] ha = new int[5];
        h1.CopyTo(ha, 1, 2);
        Console.WriteLine(ha[0] + " " + (ha[1] + ha[2] > 0) + " " + ha[3]);
        Try("CopyTo", () => { h1.CopyTo(new int[1]); return null; });
        Try("modified", () => { foreach (int x in h1) h1.Add(99); return null; });
        Try("remove while enumerating", () => { foreach (int x in new HashSet<int>(h1)) h1.Remove(x); return h1.Count; });
        h1.TrimExcess();
        h1.Clear();
        Console.WriteLine(h1.Count);
    }

    static List<int> SortedCopy(IEnumerable<int> values)
    {
        List<int> copy = new List<int>(values);
        copy.Sort();
        return copy;
    }
}

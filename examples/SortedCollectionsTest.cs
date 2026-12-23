using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;

// SortedSet, SortedDictionary, SortedList and LinkedList against .NET: ordering with default and custom comparers,
// views (GetViewBetween), set operations, Min/Max, key and value collections, indexers, the enumerators'
// invalidation, the non-generic interfaces, and the exceptions and messages of invalid calls.
class SortedCollectionsTest
{
    static string S<T>(IEnumerable<T> seq) => "[" + string.Join(",", seq) + "]";

    static void Try(string label, Func<object> f)
    {
        try
        {
            object r = f();
            Console.WriteLine(label + ": " + (r is IEnumerable e && !(r is string) ? Join(e) : r == null ? "null" : r.ToString()));
        }
        catch (Exception e)
        {
            Console.WriteLine(label + ": " + e.GetType().Name + ": " + e.Message);
        }
    }

    static string Join(IEnumerable values)
    {
        List<string> parts = new List<string>();
        foreach (object value in values)
        {
            parts.Add(value == null ? "null" : value.ToString());
        }
        return "[" + string.Join(",", parts) + "]";
    }

    static void Main()
    {
        Console.WriteLine("-- SortedSet");
        SortedSet<int> set = new SortedSet<int> { 5, 1, 9, 3, 7, 3 };
        Console.WriteLine(S(set) + " " + set.Count + " " + set.Min + " " + set.Max + " " + set.Add(4) + " " + set.Add(4) + " " + set.Remove(9) + " " + set.Remove(9) + " " + S(set.Reverse()));
        SortedSet<int> view = set.GetViewBetween(3, 6);
        Console.WriteLine(S(view) + " " + view.Count + " " + view.Min + " " + view.Max + " " + view.Contains(1));
        view.Add(6);
        Console.WriteLine(S(set) + " " + S(view));
        Try("view add outside", () => view.Add(10));
        Try("view lower > upper", () => set.GetViewBetween(5, 2));
        set.RemoveWhere(x => x % 2 == 0);
        Console.WriteLine(S(set) + " " + S(view));
        SortedSet<int> other = new SortedSet<int> { 3, 5, 8, 10 };
        SortedSet<int> u = new SortedSet<int>(set);
        u.UnionWith(other);
        SortedSet<int> i2 = new SortedSet<int>(set);
        i2.IntersectWith(other);
        SortedSet<int> e2 = new SortedSet<int>(set);
        e2.ExceptWith(other);
        SortedSet<int> x2 = new SortedSet<int>(set);
        x2.SymmetricExceptWith(new[] { 1, 2, 3 });
        Console.WriteLine(S(u) + S(i2) + S(e2) + S(x2));
        Console.WriteLine(set.IsSubsetOf(u) + " " + set.IsProperSubsetOf(set) + " " + u.IsSupersetOf(set) + " " + u.IsProperSupersetOf(set) + " " + set.Overlaps(other) + " " + set.SetEquals(new[] { 7, 5, 3, 1, 1 }));
        SortedSet<string> words = new SortedSet<string>(new[] { "b", "A", "a", "C" }, StringComparer.OrdinalIgnoreCase);
        Console.WriteLine(S(words) + " " + words.Contains("c") + " " + (words.Comparer == StringComparer.OrdinalIgnoreCase) + " " + S(new SortedSet<string>(new[] { "b", "A", "a" }, StringComparer.Ordinal)));
        int[] dest = new int[6];
        set.CopyTo(dest, 1);
        Console.WriteLine(S(dest));
        Try("copy short", () => { set.CopyTo(new int[2]); return null; });
        Try("modified", () => { foreach (int v in set) set.Add(100); return null; });
        IEqualityComparer<SortedSet<int>> sc = SortedSet<int>.CreateSetComparer();
        Console.WriteLine(sc.Equals(new SortedSet<int> { 1, 2 }, new SortedSet<int> { 2, 1 }) + " " + sc.Equals(new SortedSet<int> { 1 }, new SortedSet<int> { 2 }) + " " + (sc.GetHashCode(new SortedSet<int> { 1, 2 }) == sc.GetHashCode(new SortedSet<int> { 2, 1 })));
        set.Clear();
        Console.WriteLine(set.Count + " " + set.Min + " " + set.Max);

        Console.WriteLine("-- SortedDictionary");
        SortedDictionary<string, int> sd = new SortedDictionary<string, int> { ["pear"] = 3, ["apple"] = 1, ["fig"] = 2 };
        sd["kiwi"] = 4;
        sd["fig"] = 20;
        Console.WriteLine(S(sd) + " " + sd.Count + " " + S(sd.Keys) + " " + S(sd.Values) + " " + sd.ContainsKey("fig") + " " + sd.ContainsValue(4) + " " + sd.TryGetValue("x", out int v1) + v1);
        Try("missing key", () => sd["nope"]);
        Try("duplicate", () => { sd.Add("pear", 1); return null; });
        Try("null key", () => sd[null]);
        Console.WriteLine(sd.Remove("apple") + " " + sd.Remove("apple") + " " + S(sd));
        SortedDictionary<string, int> sdi = new SortedDictionary<string, int>(StringComparer.OrdinalIgnoreCase) { ["B"] = 1, ["a"] = 2 };
        Console.WriteLine(S(sdi) + sdi["b"] + " " + S(new SortedDictionary<int, string>(new Dictionary<int, string> { [3] = "c", [1] = "a" })));
        IDictionary id = sd;
        Console.WriteLine(id["kiwi"] + " " + (id["nope"] == null) + " " + id.Contains("pear") + " " + id.IsFixedSize + " " + id.IsReadOnly);
        Try("idict wrong key type", () => id[5]);
        KeyValuePair<string, int>[] pairs = new KeyValuePair<string, int>[3];
        ((ICollection<KeyValuePair<string, int>>)sd).CopyTo(pairs, 0);
        Console.WriteLine(S(pairs));
        Try("modified", () => { foreach (var kv in sd) sd["zzz"] = 1; return null; });
        Try("value modified", () => { foreach (var kv in sd) sd["kiwi"] = 5; return S(sd); });
        string[] keys = new string[sd.Count];
        sd.Keys.CopyTo(keys, 0);
        Console.WriteLine(S(keys));

        Console.WriteLine("-- SortedList");
        SortedList<int, string> sl = new SortedList<int, string> { { 30, "c" }, { 10, "a" }, { 20, "b" } };
        Console.WriteLine(S(sl) + " " + sl.Capacity + " " + sl.IndexOfKey(20) + " " + sl.IndexOfValue("c") + " " + sl.IndexOfKey(5) + " " + S(sl.Keys) + S(sl.Values) + sl.Keys[1] + sl.Values[2]);
        sl.RemoveAt(0);
        sl[5] = "z";
        Console.WriteLine(S(sl) + " " + sl.ContainsKey(5) + sl.ContainsValue("q") + " " + sl.Count);
        Try("keys readonly", () => { sl.Keys.Add(1); return null; });
        Try("removeat", () => { sl.RemoveAt(10); return null; });
        Try("capacity", () => { sl.Capacity = 1; return null; });
        Try("missing", () => sl[99]);
        Try("dup", () => { sl.Add(5, "x"); return null; });
        Try("modified", () => { foreach (var kv in sl) sl.Remove(5); return null; });
        sl.TrimExcess();
        Console.WriteLine(sl.Capacity + " " + S(new SortedList<string, int>(StringComparer.OrdinalIgnoreCase) { { "B", 1 }, { "a", 2 } }.Keys));
        IDictionary nsl = sl;
        Console.WriteLine(nsl[20] + " " + nsl.Contains(30) + " " + Join(nsl.Keys));

        Console.WriteLine("-- LinkedList");
        LinkedList<int> ll = new LinkedList<int>(new[] { 1, 2, 3 });
        LinkedListNode<int> two = ll.Find(2);
        ll.AddBefore(two, 15);
        ll.AddAfter(two, 25);
        ll.AddFirst(0);
        ll.AddLast(4);
        Console.WriteLine(S(ll) + " " + ll.Count + " " + ll.First.Value + " " + ll.Last.Value + " " + two.Previous.Value + " " + two.Next.Value + " " + (two.List == ll));
        ll.Remove(two);
        Console.WriteLine(S(ll) + " " + (two.List == null) + " " + (two.Next == null) + " " + ll.Remove(99) + " " + ll.Contains(25) + " " + (ll.FindLast(3) == ll.Last.Previous));
        ll.RemoveFirst();
        ll.RemoveLast();
        Console.WriteLine(S(ll) + " " + S(ll.Reverse()));
        Try("readd node", () => { LinkedListNode<int> n = ll.First; ll.AddLast(n); return null; });
        Try("foreign node", () => { ll.AddAfter(new LinkedListNode<int>(5), 1); return null; });
        Try("empty remove", () => { new LinkedList<int>().RemoveFirst(); return null; });
        Try("modified", () => { foreach (int x in ll) ll.AddLast(1); return null; });
        LinkedListNode<string> lone = new LinkedListNode<string>("s");
        Console.WriteLine(lone.Value + " " + (lone.List == null) + " " + (lone.Next == null));
        int[] lla = new int[ll.Count + 1];
        ll.CopyTo(lla, 1);
        Console.WriteLine(S(lla));
        ll.Clear();
        Console.WriteLine(ll.Count + " " + (ll.First == null));
    }
}

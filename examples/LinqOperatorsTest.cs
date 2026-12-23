using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;

// The System.Linq operators of the netstandard2.0 contract against .NET: results over arrays, lists, lazy sequences and
// other collections, deferred execution, argument validation (exception types and parameter names) and the
// InvalidOperationException messages of the element operators.
class LinqOperatorsTest
{
    static IEnumerable<int> Lazy(params int[] values)
    {
        foreach (int v in values)
        {
            yield return v;
        }
    }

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
            // The text of InvalidCastException comes from the runtime, not from LINQ.
            Console.WriteLine(label + ": " + e.GetType().Name + (e is InvalidCastException ? "" : ": " + e.Message));
        }
    }

    static string Join(IEnumerable values)
    {
        List<string> parts = new List<string>();
        foreach (object value in values)
        {
            parts.Add(value == null ? "" : value.ToString());
        }
        return "[" + string.Join(",", parts) + "]";
    }

    class Person
    {
        public string Name;
        public int Dept;
        public override string ToString() => Name;
    }

    static void Main()
    {
        int[] arr = { 5, 3, 8, 1, 9, 2, 7 };
        List<int> list = new List<int>(arr);
        IEnumerable<int> lazy = Lazy(arr);
        string[] sourceNames = { "array", "list", "iterator", "hash set", "queue" };
        IEnumerable<int>[] sources = { arr, list, lazy, new HashSet<int>(arr), new Queue<int>(arr) };
        for (int n = 0; n < sources.Length; n++)
        {
            IEnumerable<int> src = sources[n];
            Console.WriteLine("-- " + sourceNames[n]);
            Console.WriteLine(S(src.Where(x => x > 3)) + S(src.Where((x, i) => i % 2 == 0)) + S(src.Select(x => x * 2)) + S(src.Select((x, i) => x + i)));
            Console.WriteLine(S(src.Where(x => x > 2).Select(x => x * 10)) + S(src.Select(x => x + 1).Where(x => x % 2 == 0)) + S(src.Select(x => x).Select(x => -x)));
            Console.WriteLine(S(src.Skip(2)) + S(src.Take(3)) + S(src.Skip(1).Take(3)) + S(src.Take(5).Skip(2)) + S(src.Skip(-1)) + S(src.Take(0)) + S(src.Skip(100)));
            Console.WriteLine(S(src.SkipWhile(x => x != 8)) + S(src.TakeWhile(x => x != 1)) + S(src.SkipWhile((x, i) => i < 3)) + S(src.TakeWhile((x, i) => i < 3)));
            Console.WriteLine(S(src.Reverse()) + S(src.Append(10)) + S(src.Prepend(0)) + S(src.Concat(new[] { 4, 4 })) + S(src.Prepend(-1).Append(11).Prepend(-2)));
            Console.WriteLine(src.First() + " " + src.First(x => x > 7) + " " + src.Last() + " " + src.Last(x => x < 3) + " " + src.ElementAt(2) + " " + src.ElementAtOrDefault(50) + " " + src.Count() + " " + src.Count(x => x > 4) + " " + src.LongCount() + " " + src.LongCount(x => x < 0));
            Console.WriteLine(src.Any() + " " + src.Any(x => x > 8) + " " + src.All(x => x > 0) + " " + src.Contains(8) + " " + src.Contains(4) + " " + src.FirstOrDefault(x => x > 100) + " " + src.LastOrDefault(x => x > 100) + " " + src.SingleOrDefault(x => x == 9) + " " + src.Single(x => x == 1));
            Console.WriteLine(S(src.OrderBy(x => x)) + S(src.OrderByDescending(x => x)) + S(src.OrderBy(x => x % 3).ThenBy(x => x)) + S(src.OrderBy(x => x % 2).ThenByDescending(x => x)) + S(src.ToArray()) + S(src.ToList()));
            Console.WriteLine(S(src.Select(x => x % 3).Distinct()) + S(src.Union(new[] { 1, 20, 5 })) + S(src.Intersect(new[] { 1, 2, 3, 4 })) + S(src.Except(new[] { 1, 2, 3 })));
            Console.WriteLine(S(src.Zip(new[] { "a", "b", "c" }, (x, y) => x + y)) + S(src.SelectMany(x => Enumerable.Repeat(x, x % 3))) + S(src.SelectMany((x, i) => new[] { i })) + S(src.SelectMany(x => new[] { x, -x }, (x, y) => x * 100 + y)));
            Console.WriteLine(S(src.OrderBy(x => x).Skip(2).Take(3)) + " " + src.OrderBy(x => x).First() + " " + src.OrderByDescending(x => x).Last() + " " + src.OrderBy(x => x).ElementAt(3) + " " + S(src.OrderBy(x => x).Select(x => x * 2).Take(2)) + " " + src.OrderBy(x => x).Count());
            Console.WriteLine(src.Aggregate((a, b) => a * 10 + b) + " " + src.Aggregate(100, (a, b) => a - b) + " " + src.Aggregate("s", (a, b) => a + b, a => a.ToUpper()) + " " + src.SequenceEqual(arr) + " " + src.SequenceEqual(new[] { 5 }) + " " + S(src.DefaultIfEmpty()) + S(src.Take(0).DefaultIfEmpty(42)));
        }

        Console.WriteLine("-- empty and errors");
        int[] empty = new int[0];
        Try("First", () => empty.First());
        Try("First pred", () => arr.First(x => x > 100));
        Try("Last", () => Lazy().Last());
        Try("Last pred", () => list.Last(x => x > 100));
        Try("Single", () => arr.Single());
        Try("Single empty", () => empty.Single());
        Try("Single pred many", () => arr.Single(x => x > 1));
        Try("Single pred none", () => arr.Single(x => x > 100));
        Try("SingleOrDefault many", () => arr.SingleOrDefault());
        Try("SingleOrDefault pred many", () => lazy.SingleOrDefault(x => x > 1));
        Try("ElementAt", () => arr.ElementAt(7));
        Try("ElementAt lazy", () => lazy.ElementAt(-1));
        Try("ElementAt list", () => list.ElementAt(10));
        Try("Aggregate empty", () => empty.Aggregate((a, b) => a + b));
        Try("Min empty", () => empty.Min());
        Try("Max empty", () => Lazy().Max());
        Try("Average empty", () => empty.Average());
        Try("Where null", () => ((int[])null).Where(x => true));
        Try("Where null pred", () => arr.Where((Func<int, bool>)null));
        Try("Select null", () => arr.Select((Func<int, int>)null));
        Try("SelectMany null", () => arr.SelectMany((Func<int, IEnumerable<int>>)null));
        Try("Zip null", () => arr.Zip((int[])null, (a, b) => a));
        Try("Concat null", () => arr.Concat(null));
        Try("Join null", () => arr.Join((int[])null, a => a, b => b, (a, b) => a));
        Try("GroupBy null", () => arr.GroupBy((Func<int, int>)null));
        Try("ToDictionary null", () => arr.ToDictionary((Func<int, int>)null));
        Try("ToDictionary dup", () => new[] { 1, 1 }.ToDictionary(x => x));
        Try("ToDictionary null key", () => new[] { "a", null }.ToDictionary(x => x));
        Try("OrderBy null", () => arr.OrderBy((Func<int, int>)null));
        Try("ThenBy null", () => arr.OrderBy(x => x).ThenBy((Func<int, int>)null));
        Try("Range neg", () => Enumerable.Range(0, -1));
        Try("Range overflow", () => Enumerable.Range(int.MaxValue, 2));
        Try("Repeat neg", () => Enumerable.Repeat(1, -1));
        Try("Cast", () => new object[] { 1, "a" }.Cast<int>().ToList() is List<int>);
        Try("Cast boxed long", () => new object[] { 1L }.Cast<int>().First() == 1);
        Try("Range", () => Enumerable.Range(3, 4));
        Try("Repeat", () => Enumerable.Repeat("x", 3));
        Try("Empty", () => Enumerable.Empty<int>());
        Try("Range ops", () => Enumerable.Range(1, 10).Skip(2).Take(5).Select(x => x * x).Where(x => x % 2 == 1));
        Try("Range last", () => Enumerable.Range(1, 10).Last() + Enumerable.Range(1, 10).ElementAt(4) + Enumerable.Range(1, 10).Count());
        Try("Repeat ops", () => Enumerable.Repeat(7, 4).Skip(1).Concat(Enumerable.Repeat(1, 2)).Reverse());

        Console.WriteLine("-- grouping and joins");
        Person[] people =
        {
            new Person { Name = "ann", Dept = 1 }, new Person { Name = "bob", Dept = 2 }, new Person { Name = "cid", Dept = 1 },
            new Person { Name = "dan", Dept = 3 }, new Person { Name = "eve", Dept = 2 }, new Person { Name = "fay", Dept = 1 }
        };
        string[] depts = { "zero", "one", "two", "four" };
        foreach (IGrouping<int, Person> g in people.GroupBy(p => p.Dept))
        {
            Console.WriteLine(g.Key + ": " + S(g) + " " + g.Count());
        }
        Console.WriteLine(S(people.GroupBy(p => p.Dept, p => p.Name.ToUpper()).Select(g => g.Key + "=" + S(g))));
        Console.WriteLine(S(people.GroupBy(p => p.Dept, (k, ps) => k + ":" + ps.Count())));
        Console.WriteLine(S(people.GroupBy(p => p.Dept, p => p.Name, (k, ns) => k + ":" + string.Concat(ns))));
        Console.WriteLine(S(people.GroupBy(p => p.Name.Substring(0, 1), StringComparer.OrdinalIgnoreCase).Select(g => g.Key)));
        Console.WriteLine(S(new[] { "a", "B", "b", "A", "c" }.GroupBy(s => s, StringComparer.OrdinalIgnoreCase).Select(g => g.Key + S(g))));
        Console.WriteLine(S(new[] { "a", "B", "b", "A" }.GroupBy(s => s, s => s + "!", StringComparer.OrdinalIgnoreCase).Select(g => g.Key + S(g))));
        Console.WriteLine(S(new[] { "a", "B", "b", "A" }.GroupBy(s => s, (k, v) => k + v.Count(), StringComparer.OrdinalIgnoreCase)));
        Console.WriteLine(S(new[] { "a", "B", "b", "A" }.GroupBy(s => s, s => s.Length, (k, v) => k + v.Sum(), StringComparer.OrdinalIgnoreCase)));
        Console.WriteLine(S(people.Join(Enumerable.Range(0, 4), p => p.Dept, i => i, (p, i) => p.Name + depts[i])));
        Console.WriteLine(S(new[] { "A", "b" }.Join(new[] { "a", "B", "a" }, x => x, y => y, (x, y) => x + y, StringComparer.OrdinalIgnoreCase)));
        Console.WriteLine(S(Enumerable.Range(0, 5).GroupJoin(people, i => i, p => p.Dept, (i, ps) => i + ":" + S(ps))));
        Console.WriteLine(S(new[] { "A", "c" }.GroupJoin(new[] { "a", "B", "a" }, x => x, y => y, (x, ys) => x + ys.Count(), StringComparer.OrdinalIgnoreCase)));
        ILookup<int, string> lookup = people.ToLookup(p => p.Dept, p => p.Name);
        Console.WriteLine(lookup.Count + " " + S(lookup[1]) + " " + S(lookup[7]) + " " + lookup.Contains(2) + " " + lookup.Contains(9) + " " + S(lookup.Select(g => g.Key)));
        ILookup<string, string> ci = new[] { "x", "X", "y" }.ToLookup(s => s, StringComparer.OrdinalIgnoreCase);
        Console.WriteLine(ci.Count + " " + S(ci["X"]) + " " + S(people.ToLookup(p => p.Dept)[2]) + " " + S(new[] { "q", "Q" }.ToLookup(s => s, s => s.Length, StringComparer.OrdinalIgnoreCase)["q"]));
        Lookup<int, string> concrete = (Lookup<int, string>)lookup;
        Console.WriteLine(S(concrete.ApplyResultSelector((k, v) => k * 10 + v.Count())));
        Dictionary<int, string> dict = people.ToDictionary(p => p.Name.Length * 10 + p.Name[0] - 'a', p => p.Name);
        Console.WriteLine(S(dict.Keys) + S(dict.Values) + S(new[] { "a", "B" }.ToDictionary(s => s, StringComparer.OrdinalIgnoreCase).Keys) + new[] { "a", "B" }.ToDictionary(s => s, s => s.Length, StringComparer.OrdinalIgnoreCase)["b"]);

        Console.WriteLine("-- sets with comparers");
        string[] words = { "apple", "Apple", "BANANA", "banana", "cherry" };
        Console.WriteLine(S(words.Distinct()) + S(words.Distinct(StringComparer.OrdinalIgnoreCase)) + S(words.Union(new[] { "APPLE", "kiwi" }, StringComparer.OrdinalIgnoreCase)));
        Console.WriteLine(S(words.Intersect(new[] { "APPLE", "cherry" }, StringComparer.OrdinalIgnoreCase)) + S(words.Except(new[] { "BANANA" }, StringComparer.OrdinalIgnoreCase)) + words.Contains("CHERRY", StringComparer.OrdinalIgnoreCase));
        Console.WriteLine(words.SequenceEqual(words.Select(w => w.ToUpper()), StringComparer.OrdinalIgnoreCase) + " " + S(words.OrderBy(w => w, StringComparer.Ordinal)) + S(words.OrderByDescending(w => w, StringComparer.OrdinalIgnoreCase)));
        Console.WriteLine(S(words.OrderBy(w => w.Length).ThenBy(w => w, StringComparer.Ordinal)) + S(words.OrderBy(w => w.Length).ThenByDescending(w => w, StringComparer.OrdinalIgnoreCase)));

        Console.WriteLine("-- casts and types");
        IEnumerable mixed = new object[] { 1, "two", 3, null, 4.5, "six" };
        Console.WriteLine(S(mixed.OfType<int>()) + S(mixed.OfType<string>()) + S(mixed.OfType<object>().Select(o => o.GetType().Name)) + S(new object[] { "a", "b" }.Cast<string>()));
        IEnumerable<object> covariant = new string[] { "p", "q" };
        Console.WriteLine(S(covariant.Cast<string>()) + S(covariant.OfType<string>()) + S(covariant.AsEnumerable()) + S(new List<int> { 1, 2 }.Cast<int>()));
        Console.WriteLine(S(new int?[] { 1, null, 3 }.OfType<int>()) + S(new int?[] { 1, null }.DefaultIfEmpty()) + S(new string[0].DefaultIfEmpty()) + S(new string[0].DefaultIfEmpty("d")));

        Console.WriteLine("-- deferred execution");
        List<int> source = new List<int> { 1, 2, 3 };
        IEnumerable<int> query = source.Where(x => x > 1).Select(x => x * 10);
        source.Add(4);
        Console.WriteLine(S(query));
        IEnumerable<int> ordered = source.OrderByDescending(x => x);
        source.Add(0);
        Console.WriteLine(S(ordered) + S(source.Reverse<int>()));
        IEnumerator<int> en = query.GetEnumerator();
        Console.WriteLine(en.MoveNext() + " " + en.Current);
        source.Add(9);
        try
        {
            en.MoveNext();
            Console.WriteLine("no exception");
        }
        catch (InvalidOperationException e)
        {
            Console.WriteLine(e.Message);
        }
        IEnumerable<int> iter = arr.Select(x => x);
        Console.WriteLine(ReferenceEquals(iter.GetEnumerator(), iter) + " " + S(iter) + S(iter));
    }
}

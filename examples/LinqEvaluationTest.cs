using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;

// How often LINQ calls selectors, predicates, key selectors, comparers and collection members, against .NET: the
// shortcuts .NET takes for arrays, lists, ICollection<T> and its own iterators (Count, ElementAt, Last, Skip and Take
// over a projection, OrderBy followed by First) are observable through side effects, and so is the stability of
// ordering.
class LinqEvaluationTest
{
    static int calls;
    static readonly List<string> log = new List<string>();

    static int Count(int x)
    {
        calls++;
        return x;
    }

    static IEnumerable<int> Lazy(params int[] values)
    {
        foreach (int v in values)
        {
            log.Add("yield " + v);
            yield return v;
        }
        log.Add("end");
    }

    static void Report(string label, Func<object> f)
    {
        calls = 0;
        log.Clear();
        string result;
        try
        {
            object r = f();
            result = r is IEnumerable e && !(r is string) ? Join(e) : r?.ToString() ?? "null";
        }
        catch (Exception e)
        {
            result = e.GetType().Name;
        }
        Console.WriteLine(label + ": " + result + " calls=" + calls + (log.Count > 0 ? " log=" + string.Join("|", log) : ""));
    }

    static string Join(IEnumerable values)
    {
        List<string> parts = new List<string>();
        foreach (object value in values)
        {
            parts.Add(value.ToString());
        }
        return "[" + string.Join(",", parts) + "]";
    }

    // An ICollection<T> that records which of its members LINQ uses.
    class Recorder : ICollection<int>
    {
        private readonly List<int> _items;

        public Recorder(params int[] items)
        {
            _items = new List<int>(items);
        }

        public int Count
        {
            get
            {
                log.Add("Count");
                return _items.Count;
            }
        }

        public bool IsReadOnly => true;

        public void Add(int item) => throw new NotSupportedException();

        public void Clear() => throw new NotSupportedException();

        public bool Contains(int item)
        {
            log.Add("Contains");
            return _items.Contains(item);
        }

        public void CopyTo(int[] array, int arrayIndex)
        {
            log.Add("CopyTo");
            _items.CopyTo(array, arrayIndex);
        }

        public bool Remove(int item) => throw new NotSupportedException();

        public IEnumerator<int> GetEnumerator()
        {
            log.Add("GetEnumerator");
            return _items.GetEnumerator();
        }

        IEnumerator IEnumerable.GetEnumerator() => GetEnumerator();
    }

    class Key
    {
        public int K;
        public string Tag;
        public override string ToString() => K + Tag;
    }

    static void Main()
    {
        int[] arr = { 4, 1, 3, 1, 5, 9, 2, 6 };
        List<int> list = new List<int>(arr);
        foreach (string kind in new[] { "array", "list", "lazy", "range" })
        {
            Func<IEnumerable<int>> src = () => kind == "array" ? arr : kind == "list" ? list : kind == "lazy" ? Lazy(arr) : Enumerable.Range(1, 8);
            Console.WriteLine("-- " + kind);
            Report("Select.Count", () => src().Select(Count).Count());
            Report("Select.ElementAt", () => src().Select(Count).ElementAt(5));
            Report("Select.Last", () => src().Select(Count).Last());
            Report("Select.First", () => src().Select(Count).First());
            Report("Select.Skip", () => src().Select(Count).Skip(6).ToList());
            Report("Select.Take", () => src().Select(Count).Take(2).ToArray());
            Report("Select.Skip.Take.Count", () => src().Select(Count).Skip(2).Take(3).Count());
            Report("Select.ToArray", () => src().Select(Count).ToArray().Length);
            Report("Select.Any", () => src().Select(Count).Any());
            Report("Select.Contains", () => src().Select(Count).Contains(3));
            Report("Where.Count", () => src().Where(x => Count(x) > 2).Count());
            Report("Where.First", () => src().Where(x => Count(x) > 4).First());
            Report("Where.Last", () => src().Where(x => Count(x) > 4).Last());
            Report("Where.Select.ElementAt", () => src().Where(x => Count(x) > 1).Select(Count).ElementAt(2));
            Report("OrderBy.First", () => src().OrderBy(Count).First());
            Report("OrderBy.Last", () => src().OrderByDescending(Count).Last());
            Report("OrderBy.ElementAt", () => src().OrderBy(Count).ElementAt(3));
            Report("OrderBy.Skip.Take", () => src().OrderBy(Count).Skip(2).Take(3).ToList());
            Report("OrderBy.Count", () => src().OrderBy(Count).Count());
            Report("OrderBy.ThenBy", () => src().OrderBy(x => Count(x) % 3).ThenBy(Count).ToArray());
            Report("Reverse.First", () => src().Select(Count).Reverse().First());
            Report("Distinct.Count", () => src().Select(Count).Distinct().Count());
            Report("Concat.Count", () => src().Select(Count).Concat(src()).Count());
            Report("Append.Count", () => src().Select(Count).Append(1).Count());
            Report("SelectMany.Count", () => src().SelectMany(x => new[] { Count(x) }).Count());
            Report("Cast.Count", () => src().Cast<int>().Count());
            Report("ToDictionary", () => src().Distinct().ToDictionary(Count).Count);
            Report("Zip.Count", () => src().Zip(src(), (a, b) => Count(a + b)).Count());
        }

        Console.WriteLine("-- collections");
        Report("ICollection Count", () => new Recorder(1, 2, 3).Count());
        Report("ICollection Count pred", () => new Recorder(1, 2, 3).Count(x => x > 1));
        Report("ICollection Contains", () => new Recorder(1, 2, 3).Contains(2));
        Report("ICollection ToArray", () => new Recorder(1, 2, 3).ToArray().Length);
        Report("ICollection ToList", () => new Recorder(1, 2, 3).ToList().Count);
        Report("ICollection Any", () => new Recorder(1, 2, 3).Any());
        Report("ICollection Select.ToList", () => new Recorder(1, 2).Select(x => x).ToList().Count);
        Report("ICollection Concat.ToArray", () => new Recorder(1).Concat(new Recorder(2)).ToArray().Length);
        Report("ICollection ElementAt", () => new Recorder(1, 2, 3).ElementAt(1));
        Report("ICollection Reverse", () => new Recorder(1, 2, 3).Reverse().First());
        Report("ICollection Skip", () => new Recorder(1, 2, 3).Skip(1).First());
        Report("ICollection SequenceEqual", () => new Recorder(1, 2).SequenceEqual(new Recorder(1, 2, 3)));
        Report("ICollection DefaultIfEmpty", () => new Recorder().DefaultIfEmpty(7).First());
        Report("ICollection Last", () => new Recorder(1, 2, 3).Last());

        Console.WriteLine("-- laziness");
        Report("Where lazy", () => { IEnumerable<int> q = Lazy(1, 2, 3).Where(x => Count(x) > 1); return calls; });
        Report("Take stops", () => Lazy(1, 2, 3, 4).Take(2).ToList());
        Report("TakeWhile stops", () => Lazy(1, 2, 3, 4).TakeWhile(x => x < 2).ToList());
        Report("First stops", () => Lazy(5, 6, 7).First(x => x > 5));
        Report("Any stops", () => Lazy(5, 6, 7).Any(x => x == 5));
        Report("All stops", () => Lazy(5, 6, 7).All(x => x == 9));
        Report("Contains stops", () => Lazy(5, 6, 7).Contains(6));
        Report("ElementAt stops", () => Lazy(5, 6, 7).ElementAt(1));
        Report("Single scans", () => Lazy(5, 6, 7).Single(x => x == 5));
        Report("Zip stops", () => Lazy(1, 2, 3).Zip(Lazy(9), (a, b) => a + b).ToList());
        Report("SequenceEqual stops", () => Lazy(1, 2, 3).SequenceEqual(Lazy(1, 5, 3)));
        Report("GroupBy lazy", () => { var g = Lazy(1, 2).GroupBy(x => x); return log.Count; });
        Report("Distinct streams", () => Lazy(1, 1, 2).Distinct().First());
        Report("Union streams", () => Lazy(1, 2).Union(Lazy(3)).First());
        Report("Intersect buffers second", () => Lazy(1, 2).Intersect(Lazy(2, 3)).First());
        Report("Except buffers second", () => Lazy(1, 2).Except(Lazy(1)).First());
        Report("Join buffers inner", () => Lazy(1, 2).Join(Lazy(2, 1), a => a, b => b, (a, b) => a).First());
        Report("Reverse buffers", () => Lazy(1, 2, 3).Reverse().First());
        Report("Skip enumerates", () => Lazy(1, 2, 3).Skip(2).First());

        Console.WriteLine("-- stability");
        Key[] keys = new Key[30];
        for (int i = 0; i < keys.Length; i++)
        {
            keys[i] = new Key { K = (i * 7) % 4, Tag = ((char)('a' + i % 26)).ToString() };
        }
        Console.WriteLine(string.Join(" ", keys.OrderBy(k => k.K)));
        Console.WriteLine(string.Join(" ", keys.OrderByDescending(k => k.K)));
        Console.WriteLine(string.Join(" ", keys.OrderBy(k => k.K % 2).ThenByDescending(k => k.K)));
        Console.WriteLine(string.Join(" ", keys.OrderBy(k => k.K).Skip(10).Take(8)));
        Console.WriteLine(keys.OrderBy(k => k.K).First() + " " + keys.OrderBy(k => k.K).Last() + " " + keys.OrderByDescending(k => k.K).First() + " " + keys.OrderBy(k => k.K).ElementAt(9));
        int comparisons = 0;
        IComparer<int> counting = Comparer<int>.Create((a, b) => { comparisons++; return a.CompareTo(b); });
        int[] big = Enumerable.Range(0, 200).Select(i => (i * 37) % 101).ToArray();
        int firstKey = big.OrderBy(x => x, counting).First();
        Console.WriteLine(firstKey + " comparisons=" + comparisons);
        comparisons = 0;
        List<int> sorted = big.OrderBy(x => x, counting).ToList();
        Console.WriteLine(sorted[100] + " comparisons=" + comparisons);
    }
}

using System;
using System.Collections.Generic;

// Array.Sort and List.Sort with the default comparer against .NET: the NaN pre-pass of floating-point keys (where the
// order of NaNs, negative and positive zeros and the items follows), null keys, keys with items, a CompareTo that
// is inconsistent (sorting keys alone stays in range; with items it may throw, and elements outside the sorted range
// never move), the same for a comparer that is not the default one, BinarySearch, and an explicit Comparer<T>.Default,
// which takes the same path.
class SortDefaultComparerTest
{
    struct Version2 : IComparable<Version2>
    {
        public int Major;
        public int Tag;
        public Version2(int major, int tag) { Major = major; Tag = tag; }
        public int CompareTo(Version2 other) => Major.CompareTo(other.Major);
        public override string ToString() => Major + "." + Tag;
    }

    class Liar : IComparable<Liar>
    {
        public int Id;
        public Liar(int id) { Id = id; }
        public int CompareTo(Liar other) => -1;
        public override string ToString() => Id.ToString();
    }

    // Reports every key at or above 20 as smaller than the key it is compared with, and everything else as larger.
    class Edge : IComparable<Edge>
    {
        public int Id;
        public Edge(int id) { Id = id; }
        public int CompareTo(Edge other) => other.Id >= 20 ? -1 : 1;
        public override string ToString() => Id.ToString();
    }

    sealed class EdgeComparer : IComparer<Edge>
    {
        public int Compare(Edge x, Edge y) => x.CompareTo(y);
    }

    static Edge[] Edges(out int[] items)
    {
        Edge[] edges = new Edge[25];
        items = new int[25];
        for (int i = 0; i < edges.Length; i++)
        {
            edges[i] = new Edge(i);
            items[i] = edges[i].Id;
        }
        return edges;
    }

    static void SortEdges(string name, bool withItems, IComparer<Edge> comparer)
    {
        Edge[] edges = Edges(out int[] items);
        Run(name, () =>
        {
            if (withItems)
            {
                Array.Sort(edges, items, 0, 20, comparer);
            }
            else
            {
                Array.Sort(edges, 0, 20, comparer);
            }
            Console.WriteLine(name + ": sorted");
        });
        Console.WriteLine(name + " keys: " + Join(edges, e => e.ToString()) + (withItems ? " items: " + Join(items, i => i.ToString()) : ""));
    }

    static string Show(double d) => double.IsNaN(d) ? "NaN(" + BitConverter.DoubleToInt64Bits(d).ToString("X") + ")" : (d == 0 && 1 / d < 0) ? "-0" : d.ToString();

    static string Join<T>(T[] values, Func<T, string> show)
    {
        string[] parts = new string[values.Length];
        for (int i = 0; i < values.Length; i++)
        {
            parts[i] = show(values[i]);
        }
        return string.Join(" ", parts);
    }

    static void Run(string name, Action action)
    {
        try
        {
            action();
        }
        catch (Exception e)
        {
            Console.WriteLine(name + ": " + e.GetType().FullName + ": " + e.Message);
        }
    }

    static void Main()
    {
        double nan2 = BitConverter.Int64BitsToDouble(unchecked((long)0xFFF8000000000001UL));
        double[] doubles = new double[40];
        int[] tags = new int[40];
        for (int i = 0; i < doubles.Length; i++)
        {
            int k = (i * 7) % 11;
            doubles[i] = k == 0 ? double.NaN : k == 1 ? nan2 : k == 2 ? -0.0 : k == 3 ? 0.0 : k - 5;
            tags[i] = i;
        }
        double[] alone = (double[])doubles.Clone();
        Array.Sort(alone);
        Console.WriteLine("doubles: " + Join(alone, Show));
        Array.Sort(doubles, tags);
        Console.WriteLine("doubles with items: " + Join(doubles, Show));
        Console.WriteLine("items: " + Join(tags, t => t.ToString()));

        float[] floats = { 3f, float.NaN, -0f, 0f, float.NegativeInfinity, float.NaN, 1f, -0f, 0f, 2f, float.PositiveInfinity, 0f, -0f, 5f, 4f, -1f, 0f, -0f };
        Array.Sort(floats);
        Console.WriteLine("floats: " + Join(floats, f => float.IsNaN(f) ? "NaN" : (f == 0 && 1 / f < 0) ? "-0" : f.ToString()));
        double[] allNan = { double.NaN, nan2, double.NaN };
        Array.Sort(allNan);
        Console.WriteLine("all NaN: " + Join(allNan, Show));

        Version2[] versions = new Version2[50];
        for (int i = 0; i < versions.Length; i++)
        {
            versions[i] = new Version2((i * 13) % 5, i);
        }
        Array.Sort(versions);
        Console.WriteLine("structs: " + Join(versions, v => v.ToString()));
        Version2[] range = new Version2[30];
        for (int i = 0; i < range.Length; i++)
        {
            range[i] = new Version2((i * 17) % 4, i);
        }
        Array.Sort(range, 5, 20, Comparer<Version2>.Default);
        Console.WriteLine("range with Default: " + Join(range, v => v.ToString()));

        string[] strings = new string[30];
        int[] stringItems = new int[30];
        for (int i = 0; i < strings.Length; i++)
        {
            strings[i] = i % 4 == 0 ? null : "s" + ((i * 11) % 7);
            stringItems[i] = i;
        }
        string[] stringsAlone = (string[])strings.Clone();
        Array.Sort(stringsAlone, StringComparer.Ordinal);
        Console.WriteLine("strings ordinal: " + Join(stringsAlone, s => s ?? "null"));
        Array.Sort(strings, stringItems, (IComparer<string>)null);
        Console.WriteLine("strings default: " + Join(strings, s => s ?? "null"));
        Console.WriteLine("string items: " + Join(stringItems, t => t.ToString()));

        Liar[] liars = new Liar[40];
        for (int i = 0; i < liars.Length; i++)
        {
            liars[i] = new Liar(i);
        }
        Run("liars alone", () => { Array.Sort(liars); Console.WriteLine("liars alone: " + Join(liars, l => l.ToString())); });
        int[] liarItems = new int[40];
        Run("liars with items", () => { Array.Sort(liars, liarItems); Console.WriteLine("liars with items: sorted"); });
        SortEdges("edge range alone", false, null);
        SortEdges("edge range with items", true, null);
        SortEdges("edge range alone, comparer", false, new EdgeComparer());
        SortEdges("edge range with items, comparer", true, new EdgeComparer());

        List<int> list = new List<int>();
        for (int i = 0; i < 100; i++)
        {
            list.Add((i * 37) % 101);
        }
        list.Sort();
        Console.WriteLine("list: " + list[0] + " " + list[50] + " " + list[99] + " search 42: " + list.BinarySearch(42) + " search 1000: " + list.BinarySearch(1000));
        string[] sortedStrings = { null, "a", "b", "d" };
        Console.WriteLine("string search: " + Array.BinarySearch(sortedStrings, "c") + " " + Array.BinarySearch(sortedStrings, null) + " " + Array.BinarySearch(sortedStrings, "d"));
    }
}

using System;
using System.Collections;
using System.Collections.Generic;
// Array.Sort, List<T>.Sort and BinarySearch against .NET: the order of elements that compare equal (introsort is
// not stable), keys with items, ranges, comparisons, the non-generic overloads and comparer failures.
class SortTest
{
    struct Pair { public int Key; public string Name; public override string ToString() { return Key + Name; } }

    static void Main()
    {
        object dummy = null;
        int[] values = new int[50];
        for (int i = 0; i < values.Length; i++) values[i] = (i * 37 + 11) % 23;
        Array.Sort(values);
        Console.WriteLine(string.Join(",", values));
        Pair[] pairs = new Pair[40];
        for (int i = 0; i < pairs.Length; i++) pairs[i] = new Pair { Key = (i * 7) % 5, Name = ((char)('a' + i % 26)).ToString() };
        Array.Sort(pairs, (x, y) => x.Key.CompareTo(y.Key));
        Console.WriteLine(string.Join(" ", pairs));
        string[] words = { "pear", "fig", "apple", "kiwi", "date", "plum", "lime", "banana", "cherry", "grape", "melon", "peach", "mango", "lemon", "olive", "quince", "nut", "yam" };
        int[] lengths = new int[words.Length];
        for (int i = 0; i < words.Length; i++) lengths[i] = words[i].Length;
        Array.Sort(lengths, words);
        Console.WriteLine(string.Join(" ", words));
        List<string> list = new List<string>(words);
        list.Sort(StringComparer.Ordinal);
        Console.WriteLine(string.Join(" ", list) + " " + list.BinarySearch("kiwi") + " " + list.BinarySearch("zzz"));
        list.Sort((a, b) => b.Length - a.Length);
        Console.WriteLine(string.Join(" ", list));
        int[] part = { 9, 8, 7, 6, 5, 4, 3, 2, 1 };
        Array.Sort(part, 2, 4);
        Console.WriteLine(string.Join(",", part) + " " + Array.BinarySearch(new[] { 1, 3, 5, 7 }, 4));
        Array boxed = new object[] { 3, 1, 2 };
        Array.Sort(boxed);
        Console.WriteLine(string.Join(",", (object[])boxed));
        Array ints = new int[] { 5, 2, 8, 1 };
        Array.Sort(ints, new ReverseComparer());
        Console.WriteLine(string.Join(",", (int[])ints));
        try { Array.Sort(new object[] { 1, "a" }); } catch (InvalidOperationException e) { Console.WriteLine(e.Message + " | " + e.InnerException.GetType().Name); }
        try { Array.Sort(new int[3], 2, 2); } catch (ArgumentException e) { Console.WriteLine(e.Message); }
        try { new List<int>().Sort(-1, 0, null); } catch (ArgumentOutOfRangeException e) { Console.WriteLine(e.Message); }
        double[] d = { 3, double.NaN, 1, -0.0, 0.0 };
        Array.Sort(d);
        Console.WriteLine(string.Join(",", d) + " " + (dummy == null));
    }

    class ReverseComparer : IComparer
    {
        public int Compare(object x, object y) { return ((int)y).CompareTo((int)x); }
    }
}

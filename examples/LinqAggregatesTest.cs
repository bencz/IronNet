using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;

// Sum, Min, Max and Average for every element type of the netstandard2.0 contract except decimal, with and without
// selectors, over arrays, lists and lazy sequences: checked overflow, float accumulation in double, nulls in the
// nullable overloads, NaN and signed zero in Min and Max, empty sequences, and the generic Min and Max.
class LinqAggregatesTest
{
    static IEnumerable<T> Lazy<T>(params T[] values)
    {
        foreach (T v in values)
        {
            yield return v;
        }
    }

    static string F(object value) => value == null ? "null" : value is IFormattable f ? f.ToString("R", CultureInfo.InvariantCulture) : value.ToString();

    static void Try(string label, Func<object> f)
    {
        try
        {
            Console.WriteLine(label + " = " + F(f()));
        }
        catch (Exception e)
        {
            Console.WriteLine(label + ": " + e.GetType().Name + ": " + e.Message);
        }
    }

    struct Item : IComparable<Item>
    {
        public int V;
        public int CompareTo(Item other) => V.CompareTo(other.V);
        public override string ToString() => "I" + V;
    }

    class Ref : IComparable
    {
        public int V;
        public int CompareTo(object other) => V.CompareTo(((Ref)other).V);
        public override string ToString() => "R" + V;
    }

    static void Main()
    {
        int[] ints = { 3, -1, 7, 2 };
        long[] longs = { 3L, -1L, 7000000000L };
        float[] floats = { 0.1f, 0.2f, 0.3f };
        double[] doubles = { 0.1, 0.2, 0.3 };
        int?[] nints = { null, 4, null, -2 };
        long?[] nlongs = { 5, null };
        float?[] nfloats = { null, 1.5f, 2.25f };
        double?[] ndoubles = { 1.5, null, double.NaN };
        foreach (string kind in new[] { "array", "list", "lazy" })
        {
            Func<int[], IEnumerable<int>> I = a => kind == "array" ? a : kind == "list" ? new List<int>(a) : Lazy(a);
            Func<double[], IEnumerable<double>> D = a => kind == "array" ? a : kind == "list" ? new List<double>(a) : Lazy(a);
            Func<float[], IEnumerable<float>> Fl = a => kind == "array" ? a : kind == "list" ? new List<float>(a) : Lazy(a);
            Console.WriteLine("-- " + kind);
            Try("Sum int", () => I(ints).Sum());
            Try("Sum int overflow", () => I(new[] { int.MaxValue, 1 }).Sum());
            Try("Sum long", () => (kind == "array" ? longs : Lazy(longs)).Sum());
            Try("Sum long overflow", () => new[] { long.MaxValue, 1L }.Sum());
            Try("Sum float", () => Fl(floats).Sum());
            Try("Sum float big", () => Fl(new[] { float.MaxValue, float.MaxValue, -float.MaxValue }).Sum());
            Try("Sum double", () => D(doubles).Sum());
            Try("Sum double inf", () => D(new[] { double.MaxValue, double.MaxValue }).Sum());
            Try("Sum empty", () => I(new int[0]).Sum());
            Try("Min int", () => I(ints).Min());
            Try("Max int", () => I(ints).Max());
            Try("Min long", () => longs.Min());
            Try("Max long", () => Lazy(longs).Max());
            Try("Min double NaN", () => D(new[] { 1.0, double.NaN, -5.0 }).Min());
            Try("Max double NaN", () => D(new[] { double.NaN, 1.0, -5.0 }).Max());
            Try("Max double all NaN", () => D(new[] { double.NaN, double.NaN }).Max());
            Try("Min zeros", () => 1 / D(new[] { 0.0, -0.0 }).Min());
            Try("Max zeros", () => 1 / D(new[] { -0.0, 0.0 }).Max());
            Try("Min float NaN", () => Fl(new[] { 2f, float.NaN }).Min());
            Try("Max float", () => Fl(floats).Max());
            Try("Min empty", () => D(new double[0]).Min());
            Try("Max empty", () => Fl(new float[0]).Max());
            Try("Average int", () => I(ints).Average());
            Try("Average int big", () => I(new[] { int.MaxValue, int.MaxValue }).Average());
            Try("Average long", () => longs.Average());
            Try("Average long overflow", () => Lazy(long.MaxValue, 1L).Average());
            Try("Average float", () => Fl(floats).Average());
            Try("Average double", () => D(doubles).Average());
            Try("Average empty", () => D(new double[0]).Average());
        }

        Console.WriteLine("-- nullable");
        Try("Sum int?", () => nints.Sum());
        Try("Sum int? empty", () => new int?[0].Sum());
        Try("Sum int? nulls", () => new int?[] { null }.Sum());
        Try("Sum long?", () => nlongs.Sum());
        Try("Sum float?", () => nfloats.Sum());
        Try("Sum double?", () => ndoubles.Sum());
        Try("Sum int? overflow", () => new int?[] { int.MaxValue, null, 1 }.Sum());
        Try("Min int?", () => nints.Min());
        Try("Max int?", () => nints.Max());
        Try("Min int? empty", () => new int?[0].Min());
        Try("Max int? nulls", () => new int?[] { null, null }.Max());
        Try("Min long?", () => nlongs.Min());
        Try("Max long?", () => nlongs.Max());
        Try("Min float?", () => nfloats.Min());
        Try("Max float?", () => nfloats.Max());
        Try("Min double?", () => ndoubles.Min());
        Try("Max double?", () => ndoubles.Max());
        Try("Max double? NaN first", () => new double?[] { double.NaN, null, 2 }.Max());
        Try("Average int?", () => nints.Average());
        Try("Average int? nulls", () => new int?[] { null }.Average());
        Try("Average long?", () => nlongs.Average());
        Try("Average float?", () => nfloats.Average());
        Try("Average double?", () => ndoubles.Average());
        Try("Average float? empty", () => new float?[0].Average());

        Console.WriteLine("-- selectors");
        string[] words = { "pear", "fig", "banana", "kiwi" };
        Try("Sum sel int", () => words.Sum(w => w.Length));
        Try("Sum sel long", () => words.Sum(w => (long)w.Length * 1000000000));
        Try("Sum sel float", () => words.Sum(w => w.Length / 3f));
        Try("Sum sel double", () => words.Sum(w => w.Length / 3.0));
        Try("Sum sel int?", () => words.Sum(w => w.Length > 3 ? (int?)w.Length : null));
        Try("Sum sel long?", () => words.Sum(w => (long?)w.Length));
        Try("Sum sel float?", () => words.Sum(w => w[0] == 'f' ? null : (float?)w.Length));
        Try("Sum sel double?", () => words.Sum(w => (double?)w.Length / 7));
        Try("Sum sel overflow", () => words.Sum(w => int.MaxValue));
        Try("Min sel int", () => words.Min(w => w.Length));
        Try("Max sel int", () => words.Max(w => w.Length));
        Try("Min sel int?", () => words.Min(w => w.Length > 3 ? (int?)w.Length : null));
        Try("Max sel int?", () => words.Max(w => (int?)null));
        Try("Min sel long", () => words.Min(w => -(long)w.Length));
        Try("Max sel long?", () => words.Max(w => (long?)w.Length));
        Try("Min sel long?", () => words.Min(w => (long?)w.Length));
        Try("Max sel long", () => words.Max(w => (long)w.Length));
        Try("Min sel float", () => words.Min(w => w.Length / 2f));
        Try("Max sel float?", () => words.Max(w => (float?)w.Length));
        Try("Min sel float?", () => words.Min(w => w[0] == 'p' ? float.NaN : (float?)w.Length));
        Try("Max sel float", () => words.Max(w => w[0] == 'p' ? float.NaN : w.Length));
        Try("Min sel double", () => words.Min(w => w[0] == 'k' ? double.NaN : w.Length));
        Try("Max sel double", () => words.Max(w => w.Length * 1.5));
        Try("Min sel double?", () => words.Min(w => (double?)w.Length));
        Try("Max sel double?", () => words.Max(w => w.Length > 4 ? (double?)w.Length : null));
        Try("Average sel int", () => words.Average(w => w.Length));
        Try("Average sel long", () => words.Average(w => (long)w.Length));
        Try("Average sel float", () => words.Average(w => (float)w.Length));
        Try("Average sel double", () => words.Average(w => (double)w.Length));
        Try("Average sel int?", () => words.Average(w => w.Length > 3 ? (int?)w.Length : null));
        Try("Average sel long?", () => words.Average(w => (long?)null));
        Try("Average sel float?", () => words.Average(w => (float?)w.Length));
        Try("Average sel double?", () => words.Average(w => (double?)w.Length));
        Try("Min sel empty", () => new string[0].Min(w => w.Length));
        Try("Max sel null source", () => ((string[])null).Max(w => w.Length));
        Try("Max sel null selector", () => words.Max((Func<string, int>)null));
        Try("Average sel empty", () => new string[0].Average(w => (double)w.Length));

        Console.WriteLine("-- generic");
        Try("Min string", () => words.Min());
        Try("Max string", () => words.Max());
        Try("Min string nulls", () => new string[] { null, "b", null, "a" }.Min());
        Try("Max string empty", () => new string[0].Max());
        Try("Min struct", () => new[] { new Item { V = 3 }, new Item { V = 1 } }.Min());
        Try("Max struct empty", () => new Item[0].Max());
        Try("Min ref", () => new[] { new Ref { V = 3 }, null, new Ref { V = -1 } }.Min());
        Try("Max nullable generic", () => new int?[] { 3, null, 9 }.Max(x => x));
        Try("Min TResult", () => words.Min(w => w.Substring(1)));
        Try("Max TResult", () => words.Max(w => new Item { V = w.Length }));
        Try("Max TResult empty", () => new string[0].Max(w => w.Length.ToString()));
        Try("Min char", () => "hello".Min());
        Try("Max byte", () => new byte[] { 3, 200, 7 }.Max());
        Try("Min no comparable", () => new[] { new object(), new object() }.Min());
    }
}

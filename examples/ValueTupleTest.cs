using System;
using System.Collections;
using System.Collections.Generic;

// ValueTuple against .NET: construction, deconstruction, equality and ordering (also through IStructuralEquatable and
// IStructuralComparable with custom comparers), ToString of every arity including the nested rest, and
// StructuralComparisons over tuples and arrays.
class ValueTupleTest
{
    static (int Sum, string Text) Make(int a, int b) => (a + b, a + "+" + b);

    static void Main()
    {
        var pair = Make(2, 3);
        (int sum, string text) = pair;
        Console.WriteLine(pair.Sum + " " + pair.Text + " " + sum + " " + text + " " + pair);
        Console.WriteLine(ValueTuple.Create() + " " + ValueTuple.Create(1) + " " + ValueTuple.Create(1, "a") + " " + (1, 2, 3) + " " + (1, 2, 3, 4) + " " + (1, 2, 3, 4, 5));
        Console.WriteLine((1, 2, 3, 4, 5, 6) + " " + (1, 2, 3, 4, 5, 6, 7) + " " + (1, 2, 3, 4, 5, 6, 7, 8) + " " + (1, 2, 3, 4, 5, 6, 7, 8, 9, 10));
        var big = (1, 2, 3, 4, 5, 6, 7, 8, 9);
        Console.WriteLine(big.Item8 + " " + big.Item9 + " " + big.Rest + " " + big.Rest.Item2);
        Console.WriteLine((1, "a").Equals((1, "a")) + " " + (1, "a").Equals((object)(1, "b")) + " " + ((1, 2) == (1, 2)) + " " + ((1, 2) != (2, 1)) + " " + (1, 2).Equals(null));
        Console.WriteLine((1, 2).CompareTo((1, 3)) + " " + (2, 0).CompareTo((1, 9)) + " " + ((IComparable)(1, "b")).CompareTo((1, "a")) + " " + ValueTuple.Create().CompareTo(new ValueTuple()));
        try
        {
            ((IComparable)(1, 2)).CompareTo("x");
        }
        catch (ArgumentException e)
        {
            Console.WriteLine(e.Message);
        }
        Console.WriteLine(((1, "x").GetHashCode() == (1, "x").GetHashCode()) + " " + (ValueTuple.Create().GetHashCode()) + " " + ((1, 2, 3, 4, 5, 6, 7, 8, 9).GetHashCode() == (1, 2, 3, 4, 5, 6, 7, 8, 9).GetHashCode()));
        IStructuralEquatable se = ("A", 1);
        Console.WriteLine(se.Equals(("a", 1), StringComparer.OrdinalIgnoreCase) + " " + se.Equals(("a", 1), EqualityComparer<object>.Default));
        IStructuralComparable sc = (3, "b");
        Console.WriteLine(sc.CompareTo((3, "B"), StringComparer.OrdinalIgnoreCase) + " " + sc.CompareTo((2, "z"), Comparer<object>.Default));
        Dictionary<(int, string), int> map = new Dictionary<(int, string), int> { [(1, "a")] = 10, [(2, "b")] = 20 };
        Console.WriteLine(map[(2, "b")] + " " + map.ContainsKey((1, "b")));
        List<(string Name, int Age)> people = new List<(string, int)> { ("b", 3), ("a", 5), ("a", 1) };
        people.Sort();
        Console.WriteLine(string.Join(";", people));
        var nested = (1, (2, 3));
        Console.WriteLine(nested + " " + nested.Item2.Item1);
        var withNull = ((string)null, (object)null);
        Console.WriteLine(withNull + "|" + withNull.Equals((null, null)) + " " + withNull.GetHashCode().GetType().Name);
        Console.WriteLine(StructuralComparisons.StructuralEqualityComparer.Equals(new[] { 1, 2 }, new[] { 1, 2 }) + " " + StructuralComparisons.StructuralComparer.Compare(new[] { 1, 3 }, new[] { 1, 2 }) + " " + StructuralComparisons.StructuralEqualityComparer.Equals((1, new[] { 2 }), (1, new[] { 2 })));
        Console.WriteLine((StructuralComparisons.StructuralEqualityComparer.GetHashCode(new[] { 1, 2 }) == StructuralComparisons.StructuralEqualityComparer.GetHashCode(new[] { 1, 2 })) + " " + StructuralComparisons.StructuralComparer.Compare(null, new[] { 1 }) + " " + StructuralComparisons.StructuralEqualityComparer.Equals("a", "a"));
        try
        {
            StructuralComparisons.StructuralComparer.Compare(new[] { 1 }, new[] { 1, 2 });
        }
        catch (ArgumentException e)
        {
            Console.WriteLine(e.Message);
        }
    }
}

using System;
using System.Collections;
using System.Collections.Generic;

// Tuple, TupleExtensions and the static Nullable class against .NET: creation of every arity (the eighth element nests
// a Tuple), ToString, structural equality and comparison with comparers, hash consistency, conversions between
// Tuple and ValueTuple with deconstruction, and Nullable.Compare/Equals/GetUnderlyingType.
class TupleNullableTest
{
    sealed class ByLength : IEqualityComparer, IComparer
    {
        public new bool Equals(object x, object y) => x.ToString().Length == y.ToString().Length;
        public int GetHashCode(object obj) => obj.ToString().Length;
        public int Compare(object x, object y) => x.ToString().Length.CompareTo(y.ToString().Length);
    }

    static void Try(string name, Func<object> action)
    {
        try
        {
            Console.WriteLine(name + ": " + action());
        }
        catch (Exception e)
        {
            Console.WriteLine(name + ": " + e.GetType().Name + ": " + e.Message);
        }
    }

    static void Main()
    {
        var one = Tuple.Create(1);
        var two = Tuple.Create("a", 2.5);
        var three = Tuple.Create(1, "b", 'c');
        var eight = Tuple.Create(1, 2, 3, 4, 5, 6, 7, 8);
        var ten = new Tuple<int, int, int, int, int, int, int, Tuple<int, int, int>>(1, 2, 3, 4, 5, 6, 7, Tuple.Create(8, 9, 10));
        Console.WriteLine(one + " " + two + " " + three + " " + eight + " " + ten + " " + Tuple.Create<string, object>(null, null));
        Console.WriteLine(eight.Rest + " " + eight.Item7 + " " + ten.Rest.Item3 + " " + eight.GetType().Name);
        Try("bad rest", () => new Tuple<int, int, int, int, int, int, int, int>(1, 2, 3, 4, 5, 6, 7, 8));

        Console.WriteLine(Tuple.Create(1, "x").Equals(Tuple.Create(1, "x")) + " " + Tuple.Create(1, "x").Equals(Tuple.Create(1, "y")) + " " + Tuple.Create(1).Equals(1) + " " +
                          (Tuple.Create(1, "x").GetHashCode() == Tuple.Create(1, "x").GetHashCode()) + " " + eight.Equals(Tuple.Create(1, 2, 3, 4, 5, 6, 7, 8)));
        ByLength byLength = new ByLength();
        IStructuralEquatable equatable = Tuple.Create("abc", 1);
        IStructuralComparable comparable = Tuple.Create("abc", 10);
        Console.WriteLine(equatable.Equals(Tuple.Create("xyz", 2), byLength) + " " + equatable.Equals(Tuple.Create("xy", 2), byLength) + " " + (equatable.GetHashCode(byLength) == ((IStructuralEquatable)Tuple.Create("qqq", 5)).GetHashCode(byLength)) + " " +
                          comparable.CompareTo(Tuple.Create("zz", 1), byLength) + " " + comparable.CompareTo(Tuple.Create("abc", 99), byLength) + " " + comparable.CompareTo(null, byLength));
        Try("compare other type", () => ((IComparable)Tuple.Create(1)).CompareTo(Tuple.Create("x")));
        List<Tuple<int, string>> list = new List<Tuple<int, string>> { Tuple.Create(2, "b"), Tuple.Create(1, "z"), Tuple.Create(2, "a") };
        list.Sort();
        Console.WriteLine(string.Join(" ", list) + " " + new HashSet<Tuple<int, int>> { Tuple.Create(1, 1), Tuple.Create(1, 1) }.Count);

        (int a, string b) = Tuple.Create(5, "five");
        var valueTuple = Tuple.Create(1, 2, 3).ToValueTuple();
        var back = (7, "seven", 7.5).ToTuple();
        var (p, q, r, s, t, u, v, w) = Tuple.Create(1, 2, 3, 4, 5, 6, 7, 8);
        Console.WriteLine(a + b + " " + valueTuple + " " + back + " " + back.GetType().Name + " " + (p + q + r + s + t + u + v + w) + " " + (1, 2, 3, 4, 5, 6, 7, 8, 9, 10).ToTuple());

        int? some = 5;
        int? none = null;
        Console.WriteLine(Nullable.Compare(some, none) + " " + Nullable.Compare(none, some) + " " + Nullable.Compare(none, none) + " " + Nullable.Compare<int>(3, 5) + " " + Nullable.Equals(some, 5) + " " + Nullable.Equals(none, none) + " " + Nullable.Equals(some, none));
        Console.WriteLine(Nullable.GetUnderlyingType(typeof(int?)) + " [" + Nullable.GetUnderlyingType(typeof(int)) + "] [" + Nullable.GetUnderlyingType(typeof(Nullable<>)) + "] " + Nullable.GetUnderlyingType(typeof(DateTime?)).Name);
        Try("underlying null", () => Nullable.GetUnderlyingType(null));
        Console.WriteLine(some.GetValueOrDefault() + " " + none.GetValueOrDefault(9) + " [" + none + "] " + some.Equals(5) + " " + none.Equals(null) + " " + none.GetHashCode() + " " + some.HasValue);
        Try("Value of null", () => none.Value);
    }
}

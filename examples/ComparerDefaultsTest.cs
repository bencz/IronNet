using System;
using System.Collections;
using System.Collections.Generic;

// EqualityComparer<T>.Default and Comparer<T>.Default against .NET: IEquatable<T> and IComparable<T> are used when T
// implements them, even without an Equals(object) override or a non-generic IComparable; Nullable<T> compares its
// values through T's comparer; other types fall back to Equals(object) and the non-generic IComparable; null
// arguments and the non-generic interfaces of the comparers.
class ComparerDefaultsTest
{
    struct OnlyEquatable : IEquatable<OnlyEquatable>
    {
        public int V;
        public bool Equals(OnlyEquatable other) => V % 10 == other.V % 10;
        public override int GetHashCode() => V % 10;
    }

    sealed class EquatableClass : IEquatable<EquatableClass>
    {
        public int V;
        public bool Equals(EquatableClass other) { Console.Write("[IEquatable] "); return other != null && V == other.V; }
        public override bool Equals(object obj) { Console.Write("[object] "); return obj is EquatableClass c && c.V == V; }
        public override int GetHashCode() => V;
    }

    sealed class OnlyGenericComparable : IComparable<OnlyGenericComparable>
    {
        public int V;
        public int CompareTo(OnlyGenericComparable other) => other == null ? 1 : V.CompareTo(other.V);
    }

    sealed class OnlyComparable : IComparable
    {
        public int V;
        public int CompareTo(object other) => V.CompareTo(((OnlyComparable)other).V);
    }

    class BaseComparable : IComparable<BaseComparable>
    {
        public int V;
        public int CompareTo(BaseComparable other) => V.CompareTo(other.V);
    }

    sealed class DerivedComparable : BaseComparable
    {
    }

    sealed class NotComparable
    {
    }

    static void Try(string name, Func<object> action)
    {
        try
        {
            Console.WriteLine(name + ": " + action());
        }
        catch (Exception e)
        {
            Console.WriteLine(name + ": " + e.GetType().Name + ": " + e.Message + (e.InnerException == null ? "" : " / " + e.InnerException.GetType().Name + ": " + e.InnerException.Message));
        }
    }

    static void Main()
    {
        OnlyEquatable one = new OnlyEquatable { V = 1 };
        OnlyEquatable eleven = new OnlyEquatable { V = 11 };
        Console.WriteLine(EqualityComparer<OnlyEquatable>.Default.Equals(one, eleven) + " " + one.Equals((object)eleven));
        Console.WriteLine(new List<OnlyEquatable> { one }.Contains(eleven) + " " + new List<OnlyEquatable> { one }.IndexOf(eleven));
        Console.WriteLine(new HashSet<OnlyEquatable> { one }.Contains(eleven) + " " + new Dictionary<OnlyEquatable, int> { { one, 5 } }.ContainsKey(eleven));
        Console.WriteLine(Array.IndexOf(new[] { one }, eleven));
        Console.WriteLine(EqualityComparer<OnlyEquatable?>.Default.Equals(one, eleven) + " " + EqualityComparer<OnlyEquatable?>.Default.Equals(one, null) +
                          " " + EqualityComparer<OnlyEquatable?>.Default.Equals(null, null) + " " + EqualityComparer<OnlyEquatable?>.Default.GetHashCode(null));
        Console.WriteLine(EqualityComparer<EquatableClass>.Default.Equals(new EquatableClass { V = 2 }, new EquatableClass { V = 2 }));
        Console.WriteLine(EqualityComparer<EquatableClass>.Default.Equals(null, new EquatableClass()) + " " + EqualityComparer<EquatableClass>.Default.Equals(null, null) +
                          " " + EqualityComparer<EquatableClass>.Default.GetHashCode(null));
        Console.WriteLine(EqualityComparer<object>.Default.Equals(new EquatableClass { V = 3 }, new EquatableClass { V = 3 }));
        Console.WriteLine(EqualityComparer<OnlyEquatable>.Default.GetType().Name + " " + EqualityComparer<object>.Default.GetType().Name + " " +
                          EqualityComparer<int?>.Default.GetType().Name + " " + EqualityComparer<OnlyEquatable>.Default.Equals(EqualityComparer<OnlyEquatable>.Default));

        IEqualityComparer nonGeneric = EqualityComparer<OnlyEquatable>.Default;
        Console.WriteLine(nonGeneric.Equals(one, eleven) + " " + nonGeneric.Equals(null, null) + " " + nonGeneric.Equals(one, null) + " " + nonGeneric.GetHashCode(null));
        Try("equals mismatched", () => nonGeneric.Equals(one, "x"));
        Try("hash mismatched", () => nonGeneric.GetHashCode("x"));

        OnlyGenericComparable a = new OnlyGenericComparable { V = 1 };
        OnlyGenericComparable b = new OnlyGenericComparable { V = 2 };
        Console.WriteLine(Comparer<OnlyGenericComparable>.Default.Compare(a, b) + " " + Comparer<OnlyGenericComparable>.Default.Compare(null, b) + " " +
                          Comparer<OnlyGenericComparable>.Default.Compare(a, null) + " " + Comparer<OnlyGenericComparable>.Default.Compare(null, null));
        List<OnlyGenericComparable> list = new List<OnlyGenericComparable> { b, a };
        list.Sort();
        Console.WriteLine(list[0].V + " " + list.BinarySearch(b));
        Console.WriteLine(Comparer<OnlyComparable>.Default.Compare(new OnlyComparable { V = 5 }, new OnlyComparable { V = 3 }));
        Console.WriteLine(Comparer<int?>.Default.Compare(1, 2) + " " + Comparer<int?>.Default.Compare(null, 2) + " " + Comparer<int?>.Default.Compare(3, null));
        Console.WriteLine(Comparer<OnlyGenericComparable>.Default.GetType().Name + " " + Comparer<object>.Default.GetType().Name + " " + Comparer<int?>.Default.GetType().Name);
        Try("derived", () => Comparer<DerivedComparable>.Default.Compare(new DerivedComparable { V = 1 }, new DerivedComparable { V = 2 }));
        Try("not comparable", () => Comparer<NotComparable>.Default.Compare(new NotComparable(), new NotComparable()));
        NotComparable same = new NotComparable();
        Try("same instance", () => Comparer<NotComparable>.Default.Compare(same, same));
        Try("sort not comparable", () => { new List<NotComparable> { new NotComparable(), new NotComparable() }.Sort(); return "sorted"; });

        IComparer nonGenericComparer = Comparer<OnlyGenericComparable>.Default;
        Console.WriteLine(nonGenericComparer.Compare(a, b) + " " + nonGenericComparer.Compare(null, null) + " " + nonGenericComparer.Compare(null, a) + " " + nonGenericComparer.Compare(a, null));
        Try("compare mismatched", () => nonGenericComparer.Compare(a, "x"));
    }
}

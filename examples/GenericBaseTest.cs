using System;
using System.Collections.Generic;

class Gen<T>
{
    public T Value;
    public virtual string Who() { return "Gen of " + typeof(T).Name; }
}

class Derived : Gen<int>
{
    public override string Who() { return "Derived over " + base.Who(); }
}

class OfArrays<U> : Gen<U[]>
{
}

class IntList : List<int>
{
    public int Total()
    {
        int sum = 0;
        foreach (int item in this)
        {
            sum += item;
        }
        return sum;
    }
}

class ReverseComparer : Comparer<int>
{
    public override int Compare(int x, int y) { return y.CompareTo(x); }
}

class ModuloComparer : EqualityComparer<int>
{
    public override bool Equals(int x, int y) { return x % 10 == y % 10; }
    public override int GetHashCode(int value) { return value % 10; }
}

class GenericBaseTest
{
    static int Main()
    {
        object derived = new Derived();
        Console.WriteLine("is Gen<int>: " + (derived is Gen<int>));
        Console.WriteLine("subclass: " + typeof(Derived).IsSubclassOf(typeof(Gen<int>)));
        Console.WriteLine("base type matches: " + (typeof(Derived).BaseType == typeof(Gen<int>)));
        ((Gen<int>)derived).Value = 5;
        Console.WriteLine("field through base: " + ((Derived)derived).Value);
        Console.WriteLine(((Gen<int>)derived).Who());
        Console.WriteLine("generic over array: " + (new OfArrays<string>() is Gen<string[]>));

        IntList list = new IntList();
        list.Add(3);
        list.Add(4);
        Console.WriteLine("list total: " + list.Total() + ", count: " + list.Count);

        List<int> numbers = new List<int>(new int[] { 2, 9, 4 });
        numbers.Sort(new ReverseComparer());
        Console.WriteLine("sorted: " + string.Join(",", numbers));

        Dictionary<int, string> byDigit = new Dictionary<int, string>(new ModuloComparer());
        byDigit[13] = "thirteen";
        Console.WriteLine("lookup 23: " + byDigit[23]);
        return 0;
    }
}

// Overloads whose parameter types share a simple name: nested types of different classes, and types of the same name in
// different namespaces. Calls through a generic instance are MemberRefs whose signature names those types; the one
// bound must be the overload of the exact parameter type.
using System;

namespace First
{
    public class Item { }
}

namespace Second
{
    public class Item { }
}

class A
{
    public class Inner { }
}

class B
{
    public class Inner { }
}

class G<T>
{
    public string M(A.Inner value) { return "M(A.Inner)"; }
    public string M(B.Inner value) { return "M(B.Inner)"; }
    public string N(First.Item value) { return "N(First.Item)"; }
    public string N(Second.Item value) { return "N(Second.Item)"; }
    public string Arrays(A.Inner[,] value) { return "Arrays(A.Inner[,])"; }
    public string Arrays(B.Inner[,] value) { return "Arrays(B.Inner[,])"; }
    public string Generic(System.Collections.Generic.List<A.Inner> value) { return "Generic(List<A.Inner>)"; }
    public string Generic(System.Collections.Generic.List<B.Inner> value) { return "Generic(List<B.Inner>)"; }
    public static string S(B.Inner value, T other) { return "S(B.Inner, T)"; }
    public static string S(A.Inner value, T other) { return "S(A.Inner, T)"; }
}

static class Program
{
    static void Main()
    {
        G<int> g = new G<int>();
        Console.WriteLine(g.M(new A.Inner()));
        Console.WriteLine(g.M(new B.Inner()));
        Console.WriteLine(g.N(new First.Item()));
        Console.WriteLine(g.N(new Second.Item()));
        Console.WriteLine(g.Arrays(new A.Inner[1, 1]));
        Console.WriteLine(g.Arrays(new B.Inner[1, 1]));
        Console.WriteLine(g.Generic(new System.Collections.Generic.List<A.Inner>()));
        Console.WriteLine(g.Generic(new System.Collections.Generic.List<B.Inner>()));
        Console.WriteLine(G<string>.S(new A.Inner(), "x"));
        Console.WriteLine(G<string>.S(new B.Inner(), "x"));
    }
}

using System;
using System.Collections.Generic;

// Virtual dispatch through the method tables between generic virtual overloads that differ only in a parameter built
// from the method's own type parameter: GMD.G<V>(V, List<V>) overrides GMB.G<U>(U, List<U>) and not
// GMB.G<U>(U, List<int>), so a call of the second runs GMB's method, as on .NET.
class GMB
{
    public virtual string G<U>(U u, List<U> l) { return "GMB.G1"; }
    public virtual string G<U>(U u, List<int> l) { return "GMB.G2"; }
}

class GMD : GMB
{
    public override string G<V>(V v, List<V> l) { return "GMD.G"; }
}

class GenericVirtualOverloadTest
{
    static void Main()
    {
        GMB b = new GMD();
        Console.WriteLine(b.G<string>("x", new List<string>()));
        Console.WriteLine(b.G<string>("x", new List<int>()));
        Console.WriteLine(b.G<int>(1, new List<int>()));
    }
}

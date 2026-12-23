using System;
using System.Collections.Generic;

class Animal
{
    public override string ToString()
    {
        return "animal";
    }
}

class Dog : Animal
{
    public override string ToString()
    {
        return "dog";
    }
}

class ConstrainedCallTest
{
    // Calls through an unconstrained type parameter use constrained. callvirt; for a reference type it dispatches on the
    // object's own type (ECMA-335 III.2.1).
    static string Describe<T>(T value)
    {
        return "v=" + value.ToString();
    }

    static int Hash<T>(T value)
    {
        return value.GetHashCode();
    }

    static int Main()
    {
        Console.WriteLine(Describe<object>("text"));
        Console.WriteLine(Describe<object>(5));
        Console.WriteLine(Describe<Animal>(new Dog()));
        Console.WriteLine(Describe<int>(7));
        Console.WriteLine(Hash<object>("abc") == "abc".GetHashCode());

        Dictionary<object, int> map = new Dictionary<object, int>();
        map["ab"] = 1;
        Console.WriteLine("contains equal string key: " + map.ContainsKey(new string('a', 1) + "b"));

        List<object> items = new List<object>();
        items.Add(3);
        items.Add(7);
        Console.WriteLine("index of boxed 7: " + items.IndexOf(7));
        return 0;
    }
}

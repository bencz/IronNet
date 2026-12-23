using System;

// I.8.9.5: a type without beforefieldinit (one with an explicit static constructor) runs its initializer at the first
// static method call, constructor call, static field access, or instance method call of a value type.
class StaticMethodOwner
{
    static StaticMethodOwner()
    {
        Console.WriteLine("StaticMethodOwner.cctor");
    }

    public static void M()
    {
        Console.WriteLine("StaticMethodOwner.M");
    }
}

class ConstructedOwner
{
    static ConstructedOwner()
    {
        Console.WriteLine("ConstructedOwner.cctor");
    }

    public ConstructedOwner()
    {
        Console.WriteLine("ConstructedOwner.ctor");
    }
}

struct ValueOwner
{
    public int Value;

    static ValueOwner()
    {
        Console.WriteLine("ValueOwner.cctor");
    }

    public int Touch()
    {
        Console.WriteLine("ValueOwner.Touch");
        return Value;
    }
}

class FieldOwner
{
    public static int Count = 3;

    static FieldOwner()
    {
        Console.WriteLine("FieldOwner.cctor");
    }
}

class Generic<T>
{
    static Generic()
    {
        Console.WriteLine("Generic.cctor " + typeof(T).Name);
    }

    public static string Name()
    {
        return typeof(T).Name;
    }
}

static class Program
{
    static void Main()
    {
        Console.WriteLine("start");
        StaticMethodOwner.M();
        StaticMethodOwner.M();
        new ConstructedOwner();
        ValueOwner value = default(ValueOwner);
        value.Value = 0;
        Console.WriteLine(value.Touch());
        Console.WriteLine(FieldOwner.Count);
        Console.WriteLine(Generic<int>.Name());
        Console.WriteLine(Generic<string>.Name());
        Console.WriteLine("end");
    }
}

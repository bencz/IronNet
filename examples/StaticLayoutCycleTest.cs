using System;
using System.Collections.Generic;

struct First
{
    public int X;
    public static Second Shared;
    public static long Tail;
    public static KeyValuePair<int, Second>? Optional;
}

struct Second
{
    public long Y;
    public long Z;
    public static First Back;
    public First Inner;
}

struct Generic<T>
{
    public T Value;
    public static Generic<T> Default;
}

class StaticLayoutCycleTest
{
    // Statics whose types contain the declaring type by value: legal, because statics are not part of the instance.
    static int Main()
    {
        First.Shared.Z = 2;
        First.Shared.Inner.X = 4;
        First.Optional = null;
        Second local = First.Shared;
        Console.WriteLine("copy of a static: " + local.Y + " " + local.Z + " " + local.Inner.X);

        First.Shared.Y = 5;
        First.Tail = 7;
        Second.Back.X = 9;
        Console.WriteLine("statics: " + First.Shared.Y + " " + First.Tail + " " + Second.Back.X);
        Console.WriteLine("optional has value: " + First.Optional.HasValue);

        Generic<int>.Default.Value = 3;
        Console.WriteLine("generic self static: " + Generic<int>.Default.Value);
        return 0;
    }
}

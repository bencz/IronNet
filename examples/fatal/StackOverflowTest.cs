using System;

class StackOverflowTest
{
    static int Depth(int value)
    {
        return Depth(value + 1) + 1;
    }

    static int Main()
    {
        Console.WriteLine("before the overflow");
        return Depth(0);
    }
}

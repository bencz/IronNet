using System;

// Static calls with arguments and recursion.
class Calls
{
    static int Fib(int n)
    {
        return n < 2 ? n : Fib(n - 1) + Fib(n - 2);
    }

    static int Add(int a, int b)
    {
        return a + b;
    }

    static int Mix(int a, int b, int c, int d)
    {
        return (a ^ b) + (c ^ d);
    }

    static int CallLoop(int n)
    {
        int s = 0;
        for (int i = 0; i < n; i++)
        {
            s = Add(s, i);
            s = Mix(s, i, 3, 5);
        }
        return s;
    }

    static void Main(string[] args)
    {
        int scale = args.Length > 0 ? int.Parse(args[0]) : 1;
        int fib = 0;
        for (int i = 0; i < scale; i++)
        {
            fib += Fib(27);
        }
        Console.WriteLine("fib " + fib);
        Console.WriteLine("calls " + CallLoop(1000000 * scale));
    }
}
